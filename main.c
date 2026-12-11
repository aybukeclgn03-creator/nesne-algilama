/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : STM32F446RE - RGB LED renk kontrolu + buzzer
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */
#include <string.h>
#include <stdio.h>
#include <stdint.h>
/* USER CODE END Includes */

/* USER CODE BEGIN PD */
/* LED tipi: ortak KATOT = 0, ortak ANOT = 1 */
#define LED_COMMON_ANODE   0

/* Acilista LED testi (kirmizi-yesil-mavi-beyaz). Test bitince 0 yap */
#define STARTUP_LED_TEST   1

/* 1 yaparsan sadece MAVI yanar, UART'a bakmaz (donanim testi) */
#define TEST_ONLY_BLUE     0

/* RGB LED pinleri */
#define LED_R_PORT   GPIOA
#define LED_R_PIN    GPIO_PIN_8
#define LED_G_PORT   GPIOA
#define LED_G_PIN    GPIO_PIN_9
#define LED_B_PORT   GPIOC
#define LED_B_PIN    GPIO_PIN_7

/* Buzzer */
#define BUZZER_PORT         GPIOA
#define BUZZER_PIN          GPIO_PIN_5
#define BEEP_INTERVAL_MS    1000U
/* USER CODE END PD */

/* Private variables ---------------------------------------------------------*/
UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */
uint8_t rx_byte = 0;
char rx_buffer[32];
uint8_t rx_index = 0;
volatile uint8_t command_ready = 0;
char active_command[32] = "NONE";

static uint8_t cur_orange = 0;
static char last_cmd[32] = "";

static uint8_t buzzer_active = 0;
static uint8_t beep_state = 0;
static uint32_t last_beep_tick = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);

/* USER CODE BEGIN 0 */
static void Set_RGB_LED(uint8_t r, uint8_t g, uint8_t b)
{
  uint8_t r_on = (r != 0U);
  uint8_t g_on = (g != 0U);
  uint8_t b_on = (b != 0U);

#if LED_COMMON_ANODE
  r_on = !r_on; g_on = !g_on; b_on = !b_on;
#endif

  HAL_GPIO_WritePin(LED_R_PORT, LED_R_PIN, r_on ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_G_PORT, LED_G_PIN, g_on ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_B_PORT, LED_B_PIN, b_on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void Apply_Command(const char *cmd)
{
  /* Buzzer komutlari */
  if (strcmp(cmd, "BEEP_ON") == 0)
  {
    buzzer_active = 1;
    beep_state = 1;
    last_beep_tick = HAL_GetTick();
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_SET);
    return;
  }
  if (strcmp(cmd, "BEEP_OFF") == 0)
  {
    buzzer_active = 0;
    beep_state = 0;
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET);
    return;
  }

  /* Renk komutlari */
  if (strcmp(cmd, "RED") == 0)         { cur_orange = 0; Set_RGB_LED(1, 0, 0); }
  else if (strcmp(cmd, "GREEN") == 0)  { cur_orange = 0; Set_RGB_LED(0, 1, 0); }
  else if (strcmp(cmd, "BLUE") == 0)   { cur_orange = 0; Set_RGB_LED(0, 0, 1); }
  else if (strcmp(cmd, "YELLOW") == 0) { cur_orange = 0; Set_RGB_LED(1, 1, 0); }
  else if (strcmp(cmd, "PURPLE") == 0) { cur_orange = 0; Set_RGB_LED(1, 0, 1); }
  else if (strcmp(cmd, "ORANGE") == 0) { cur_orange = 1; Set_RGB_LED(1, 0, 0); }
  else                                 { cur_orange = 0; Set_RGB_LED(1, 1, 1); } /* NONE: beyaz */
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART2)
  {
    if (rx_byte == '\n' || rx_byte == '\r')
    {
      if (rx_index > 0U && command_ready == 0U)
      {
        rx_buffer[rx_index] = '\0';
        strncpy(active_command, rx_buffer, sizeof(active_command) - 1U);
        active_command[sizeof(active_command) - 1U] = '\0';
        command_ready = 1U;
      }
      rx_index = 0U;
    }
    else
    {
      if (rx_index < (sizeof(rx_buffer) - 1U))
      {
        rx_buffer[rx_index++] = (char)rx_byte;
      }
      else
      {
        rx_index = 0U;
      }
    }

    HAL_UART_Receive_IT(&huart2, &rx_byte, 1U);
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART2)
  {
    __HAL_UART_CLEAR_OREFLAG(huart);
    __HAL_UART_CLEAR_FEFLAG(huart);
    __HAL_UART_CLEAR_NEFLAG(huart);
    rx_index = 0U;
    HAL_UART_Receive_IT(&huart2, &rx_byte, 1U);
  }
}
/* USER CODE END 0 */

int main(void)
{
  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  MX_GPIO_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */

#if TEST_ONLY_BLUE
  Set_RGB_LED(0, 0, 1);
  while (1) { }
#endif

#if STARTUP_LED_TEST
  Set_RGB_LED(1, 0, 0); HAL_Delay(500);
  Set_RGB_LED(0, 1, 0); HAL_Delay(500);
  Set_RGB_LED(0, 0, 1); HAL_Delay(500);
  Set_RGB_LED(1, 1, 1); HAL_Delay(500);
#endif

  Apply_Command("NONE");

  HAL_NVIC_SetPriority(USART2_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(USART2_IRQn);

  HAL_UART_Receive_IT(&huart2, &rx_byte, 1U);
  /* USER CODE END 2 */

  /* USER CODE BEGIN WHILE */
  while (1)
  {
    if (command_ready != 0U)
    {
      char local_cmd[32];
      __disable_irq();
      strncpy(local_cmd, active_command, sizeof(local_cmd) - 1U);
      local_cmd[sizeof(local_cmd) - 1U] = '\0';
      command_ready = 0U;
      __enable_irq();

      Apply_Command(local_cmd);

      /* Komut degistiyse Python'a geri bildirim gonder */
      if (strcmp(local_cmd, last_cmd) != 0)
      {
        char reply[48];
        int n = snprintf(reply, sizeof(reply), "OK:%s\r\n", local_cmd);
        if (n > 0)
        {
          HAL_UART_Transmit(&huart2, (uint8_t *)reply, (uint16_t)n, 20);
        }
        strncpy(last_cmd, local_cmd, sizeof(last_cmd) - 1U);
        last_cmd[sizeof(last_cmd) - 1U] = '\0';
      }
    }

    /* Turuncu: kirmizi surekli, yesil ~%25 duty (yazilim PWM) */
    if (cur_orange)
    {
      Set_RGB_LED(1, ((HAL_GetTick() & 0x3U) == 0U) ? 1 : 0, 0);
    }

    /* Buzzer: 1 saniye aralikla bip */
    if (buzzer_active)
    {
      uint32_t now = HAL_GetTick();
      if ((now - last_beep_tick) >= BEEP_INTERVAL_MS)
      {
        last_beep_tick = now;
        beep_state = !beep_state;
        HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN,
                          beep_state ? GPIO_PIN_SET : GPIO_PIN_RESET);
      }
    }
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_USART2_UART_Init(void)
{
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();

  HAL_GPIO_WritePin(LED_R_PORT, LED_R_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_G_PORT, LED_G_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED_B_PORT, LED_B_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET);

  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

  GPIO_InitStruct.Pin = LED_R_PIN;
  HAL_GPIO_Init(LED_R_PORT, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = LED_G_PIN;
  HAL_GPIO_Init(LED_G_PORT, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = LED_B_PIN;
  HAL_GPIO_Init(LED_B_PORT, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = BUZZER_PIN;
  HAL_GPIO_Init(BUZZER_PORT, &GPIO_InitStruct);
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */

  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */