from datetime import datetime
import os
import time
import urllib.request

import cv2
import mediapipe as mp
import serial
from mediapipe.tasks import python as mp_python
from mediapipe.tasks.python import vision
from tinydb import Query, TinyDB
from ultralytics import YOLO

# --- KONFIGURASYON ---
SERIAL_PORT = "COM8"        # STM32 ST-Link sanal COM portu
BAUD_RATE = 115200
CAMERA_INDEX = 0
CONF_THRESHOLD = 0.50
HAND_CONF_THRESHOLD = 0.50
DB_WRITE_COOLDOWN = 2.0     # Ayni sinif icin NoSQL kayit araligi (saniye)
DB_FILE = "detections.json"
RESEND_INTERVAL = 1.0       # Komutu en az bu aralikla tekrar gonder (saniye)

TARGET_COCO_CLASSES = {"person", "cell phone", "bottle", "book"}

HAND_MODEL_FILE = "hand_landmarker.task"
HAND_MODEL_URL = (
    "https://storage.googleapis.com/mediapipe-models/hand_landmarker/"
    "hand_landmarker/float16/1/hand_landmarker.task"
)

_last_sent_time = 0.0


def ensure_hand_model(path: str):
    """El algilama modeli yoksa indirir."""
    if os.path.exists(path):
        return
    print(f"[MODEL] {path} indiriliyor...")
    urllib.request.urlretrieve(HAND_MODEL_URL, path)
    print("[MODEL] Indirme tamamlandi.")


def create_hand_landmarker(model_path: str, min_conf: float):
    options = vision.HandLandmarkerOptions(
        base_options=mp_python.BaseOptions(model_asset_path=model_path),
        running_mode=vision.RunningMode.VIDEO,
        num_hands=4,
        min_hand_detection_confidence=min_conf,
        min_hand_presence_confidence=min_conf,
        min_tracking_confidence=0.5,
    )
    return vision.HandLandmarker.create_from_options(options)


def open_serial_port(port: str, baud: int):
    try:
        ser = serial.Serial(port, baud, timeout=0.1)
        time.sleep(2.0)
        print(f"[STM32] Baglanti basarili: {port} @ {baud}")
        return ser
    except serial.SerialException as exc:
        print(f"[UYARI] Seri port acilamadi ({exc}). Simulasyon modunda devam ediliyor.")
        return None


def send_buzzer_command(ser, command: str, last_command: str) -> str:
    """Komut degisince veya RESEND_INTERVAL dolunca STM32'ye gonderir."""
    global _last_sent_time
    now = time.time()
    if command != last_command or (now - _last_sent_time) >= RESEND_INTERVAL:
        if ser is not None and ser.is_open:
            try:
                ser.write((command + "\n").encode("utf-8"))
                ser.reset_input_buffer()  # STM32'nin OK: cevaplarini temizle
            except serial.SerialException as exc:
                print(f"[HATA] Seri veri gonderilemedi: {exc}")
        if command != last_command:
            print(f"[KOMUT] -> {command}")
        _last_sent_time = now
    return command


def detect_hands(frame_bgr, landmarker, timestamp_ms: int, min_conf: float):
    h, w, _ = frame_bgr.shape
    rgb_frame = cv2.cvtColor(frame_bgr, cv2.COLOR_BGR2RGB)
    mp_image = mp.Image(image_format=mp.ImageFormat.SRGB, data=rgb_frame)
    result = landmarker.detect_for_video(mp_image, timestamp_ms)
    hand_detections = []

    for idx, landmarks in enumerate(result.hand_landmarks):
        score = min_conf
        if result.handedness and idx < len(result.handedness) and result.handedness[idx]:
            score = float(result.handedness[idx][0].score)

        if score < min_conf:
            continue

        xs = [int(lm.x * w) for lm in landmarks]
        ys = [int(lm.y * h) for lm in landmarks]

        x1 = max(0, min(xs) - 15)
        y1 = max(0, min(ys) - 15)
        x2 = min(w - 1, max(xs) + 15)
        y2 = min(h - 1, max(ys) + 15)

        hand_detections.append(("hand", score, (x1, y1, x2, y2)))

    return hand_detections


def draw_detections(frame, detections):
    for label, conf, (x1, y1, x2, y2) in detections:
        color = (255, 180, 0) if label == "hand" else (0, 220, 0)
        cv2.rectangle(frame, (x1, y1), (x2, y2), color, 2)
        caption = f"{label} ({conf:.2f})"
        cv2.putText(
            frame,
            caption,
            (x1, max(y1 - 10, 20)),
            cv2.FONT_HERSHEY_SIMPLEX,
            0.6,
            color,
            2,
        )


def print_nosql_summary(table):
    item = Query()
    all_rows = table.all()
    print("\n--- NoSQL (TinyDB) Veritabani Ozeti ---")
    print(f"Toplam kayit: {len(all_rows)}")
    for target in ["person", "hand", "cell phone", "bottle", "book"]:
        count = len(table.search(item.object == target))
        print(f"  - {target}: {count} kayit")

    print("Son 5 kayit:")
    for row in all_rows[-5:]:
        print(" ", row)


def main():
    db = TinyDB(DB_FILE)
    table = db.table("detections")

    yolo_model = YOLO("yolov8n.pt")

    ensure_hand_model(HAND_MODEL_FILE)
    hand_landmarker = create_hand_landmarker(HAND_MODEL_FILE, HAND_CONF_THRESHOLD)

    ser = open_serial_port(SERIAL_PORT, BAUD_RATE)
    cap = cv2.VideoCapture(CAMERA_INDEX)

    if not cap.isOpened():
        print("[HATA] Bilgisayar kamerasi acilamadi.")
        hand_landmarker.close()
        if ser and ser.is_open:
            ser.close()
        db.close()
        return

    last_command = ""
    last_saved_at = {}
    start_time = time.time()
    last_ts_ms = -1

    print("[BASLADI] Algilama aktif. Cikmak icin goruntu penceresinde 'q' tusuna basin.")

    try:
        while True:
            ok, frame = cap.read()
            if not ok:
                print("[UYARI] Kameradan goruntu karesi alinamadi.")
                break

            detections = []

            # 1) YOLOv8: person, cell phone, bottle, book
            yolo_results = yolo_model(frame, verbose=False)[0]
            for box in yolo_results.boxes:
                conf = float(box.conf[0])
                if conf < CONF_THRESHOLD:
                    continue

                cls_id = int(box.cls[0])
                label = yolo_model.names[cls_id]
                if label in TARGET_COCO_CLASSES:
                    x1, y1, x2, y2 = map(int, box.xyxy[0])
                    detections.append((label, conf, (x1, y1, x2, y2)))

            # 2) MediaPipe HandLandmarker: el algilama
            ts_ms = int((time.time() - start_time) * 1000)
            if ts_ms <= last_ts_ms:          # zaman damgasi artan olmali
                ts_ms = last_ts_ms + 1
            last_ts_ms = ts_ms
            detections.extend(
                detect_hands(frame, hand_landmarker, ts_ms, HAND_CONF_THRESHOLD)
            )

            draw_detections(frame, detections)

            now_epoch = time.time()
            if detections:
                last_command = send_buzzer_command(ser, "BEEP_ON", last_command)

                for label, conf, bbox in detections:
                    prev_ts = last_saved_at.get(label, 0.0)
                    if (now_epoch - prev_ts) >= DB_WRITE_COOLDOWN:
                        doc = {
                            "object": label,
                            "confidence": round(conf, 3),
                            "bbox": list(bbox),
                            "command": "BEEP_ON",
                            "timestamp": datetime.now().isoformat(timespec="seconds"),
                        }
                        table.insert(doc)
                        last_saved_at[label] = now_epoch
                        print(f"[NoSQL KAYIT] {doc}")
            else:
                last_command = send_buzzer_command(ser, "BEEP_OFF", last_command)

            cv2.imshow("Kamera - Nesne ve El Algilama", frame)
            if (cv2.waitKey(1) & 0xFF) == ord("q"):
                break

    finally:
        send_buzzer_command(ser, "BEEP_OFF", "")
        cap.release()
        cv2.destroyAllWindows()
        hand_landmarker.close()
        if ser and ser.is_open:
            ser.close()
        print_nosql_summary(table)
        db.close()


if __name__ == "__main__":
    main()