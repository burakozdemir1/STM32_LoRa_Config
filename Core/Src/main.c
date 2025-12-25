/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

#include <stdarg.h>
#include <string.h>
#include <stdio.h>

#define LORA_M0_PORT   GPIOA
#define LORA_M0_PIN    GPIO_PIN_8

#define LORA_M1_PORT   GPIOB
#define LORA_M1_PIN    GPIO_PIN_10

#define LORA_AUX_PORT  GPIOB
#define LORA_AUX_PIN   GPIO_PIN_4




#define LORA_ENABLE_LOGS        1

/* ============ MODE SELECT ============ */
/*
  0 = Normal Mode   (M1=0 M0=0)
  1 = Wake-up Mode  (M1=0 M0=1)
  2 = Power-Saving  (M1=1 M0=0)
  3 = Sleep/Config  (M1=1 M0=1)
*/
#define LORA_WORK_MODE          1
#if LORA_ENABLE_LOGS
  #define LORA_LOG(...)   printMessage(__VA_ARGS__)
#else
  #define LORA_LOG(...)   do{}while(0)
#endif
#define LORA_STRICT_AUX_SYNC   1
#define LORA_POST_TX_PROBE_MS  200

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
UART_HandleTypeDef huart1;
UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_USART1_UART_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

void printMessage(char *format,...)
{
	char commingMessage[100];
	va_list vaList;

	va_start(vaList,format);
	vsprintf(commingMessage,format,vaList);

	HAL_UART_Transmit(&huart2, (uint8_t*)commingMessage, strlen(commingMessage), HAL_MAX_DELAY);
	va_end(vaList);


}

static inline void LORA_M0(uint8_t v)
{
    HAL_GPIO_WritePin(LORA_M0_PORT, LORA_M0_PIN, v ? GPIO_PIN_SET : GPIO_PIN_RESET);
    LORA_LOG("[LORA] M0 <= %d\r\n", v);
}

static inline void LORA_M1(uint8_t v)
{
    HAL_GPIO_WritePin(LORA_M1_PORT, LORA_M1_PIN, v ? GPIO_PIN_SET : GPIO_PIN_RESET);
    LORA_LOG("[LORA] M1 <= %d\r\n", v);
}

static inline GPIO_PinState LORA_AUX(void)
{
    return HAL_GPIO_ReadPin(LORA_AUX_PORT, LORA_AUX_PIN);
}

static HAL_StatusTypeDef LORA_WaitAUXHigh(uint32_t timeout_ms)
{
    uint32_t t0 = HAL_GetTick();

    LORA_LOG("[LORA] AUX wait HIGH... (timeout=%lums) current=%s\r\n",
             timeout_ms,
             (LORA_AUX() == GPIO_PIN_SET) ? "HIGH" : "LOW");

    while (LORA_AUX() == GPIO_PIN_RESET)
    {
        if ((HAL_GetTick() - t0) > timeout_ms)
        {
            LORA_LOG("[LORA] AUX TIMEOUT! stayed LOW for > %lums\r\n", timeout_ms);
            return HAL_TIMEOUT;
        }
    }

    LORA_LOG("[LORA] AUX is HIGH (ready)\r\n");
    return HAL_OK;
}


static HAL_StatusTypeDef LORA_SetNormalMode(void)
{

#if (LORA_WORK_MODE == 0)
    LORA_LOG("\r\n[LORA] --- Set Mode: NORMAL (Mode0) M1=0 M0=0 ---\r\n");
#elif (LORA_WORK_MODE == 1)
    LORA_LOG("\r\n[LORA] --- Set Mode: WAKE-UP (Mode1) M1=0 M0=1 ---\r\n");
#elif (LORA_WORK_MODE == 2)
    LORA_LOG("\r\n[LORA] --- Set Mode: POWER-SAVING (Mode2) M1=1 M0=0 ---\r\n");
#elif (LORA_WORK_MODE == 3)
    LORA_LOG("\r\n[LORA] --- Set Mode: SLEEP/CONFIG (Mode3) M1=1 M0=1 ---\r\n");
#else
    #error "Invalid LORA_WORK_MODE"
#endif

    if (LORA_WaitAUXHigh(500) != HAL_OK)
    {
        LORA_LOG("[LORA] ERROR: AUX not HIGH before mode set\r\n");
        return HAL_TIMEOUT;
    }

#if (LORA_WORK_MODE == 0)
    LORA_M1(0); LORA_M0(0);
#elif (LORA_WORK_MODE == 1)
    LORA_M1(0); LORA_M0(1);
#elif (LORA_WORK_MODE == 2)
    LORA_M1(1); LORA_M0(0);
#elif (LORA_WORK_MODE == 3)
    LORA_M1(1); LORA_M0(1);
#endif

    LORA_LOG("[LORA] Mode pins applied. Waiting settle...\r\n");
    HAL_Delay(2);

    if (LORA_WaitAUXHigh(500) != HAL_OK)
    {
        LORA_LOG("[LORA] ERROR: AUX not HIGH after mode set\r\n");
        return HAL_TIMEOUT;
    }

    LORA_LOG("[LORA] Mode set OK (LORA_WORK_MODE=%d)\r\n", LORA_WORK_MODE);
    return HAL_OK;
}



HAL_StatusTypeDef LORA_Send(uint8_t *data, uint16_t len)
{
    LORA_LOG("\r\n[LORA] --- TX Request ---\r\n");
#if (LORA_WORK_MODE == 0)
    LORA_LOG("[LORA] Mode expected: NORMAL (Mode0) M1=0 M0=0\r\n");
#elif (LORA_WORK_MODE == 1)
    LORA_LOG("[LORA] Mode expected: WAKE-UP (Mode1) M1=0 M0=1\r\n");
#elif (LORA_WORK_MODE == 2)
    LORA_LOG("[LORA] Mode expected: POWER-SAVING (Mode2) M1=1 M0=0\r\n");
#elif (LORA_WORK_MODE == 3)
    LORA_LOG("[LORA] Mode expected: SLEEP/CONFIG (Mode3) M1=1 M0=1\r\n");
#endif
    LORA_LOG("[LORA] TX len=%u\r\n", len);

#if (LORA_WORK_MODE == 3)
    LORA_LOG("[LORA] TX ABORT: Mode3 (SLEEP/CONFIG) does not support RF TX\r\n");
    return HAL_ERROR;
#endif

    if (LORA_WaitAUXHigh(500) != HAL_OK)
    {
        LORA_LOG("[LORA] TX ABORT: AUX not HIGH before UART transmit\r\n");
        return HAL_TIMEOUT;
    }

    LORA_LOG("[LORA] UART transmit start...\r\n");
    HAL_StatusTypeDef st = HAL_UART_Transmit(&huart1, data, len, 1000);
    LORA_LOG("[LORA] UART transmit done. HAL=%d\r\n", (int)st);

    if (st != HAL_OK)
    {
        LORA_LOG("[LORA] ERROR: HAL_UART_Transmit failed\r\n");
        return HAL_ERROR;
    }

#if LORA_STRICT_AUX_SYNC
    uint32_t t0 = HAL_GetTick();
    while (LORA_AUX() == GPIO_PIN_SET)
    {
        if ((HAL_GetTick() - t0) > 200) break;
    }
    LORA_LOG("[LORA] Waiting RF finish (AUX HIGH)...\r\n");
    if (LORA_WaitAUXHigh(2000) != HAL_OK)
    {
        LORA_LOG("[LORA] ERROR: RF finish wait timeout (AUX stayed LOW)\r\n");
        return HAL_TIMEOUT;
    }
#else

    uint32_t t_probe = HAL_GetTick();
    uint8_t sawLow = 0;
    while ((HAL_GetTick() - t_probe) < LORA_POST_TX_PROBE_MS)
    {
        if (LORA_AUX() == GPIO_PIN_RESET) { sawLow = 1; break; }
    }
    LORA_LOG("[LORA] AUX busy (LOW) seen after TX? %s\r\n", sawLow ? "YES" : "NO");

    LORA_LOG("[LORA] Waiting RF finish (AUX HIGH)...\r\n");
    if (LORA_WaitAUXHigh(2000) != HAL_OK)
    {
        LORA_LOG("[LORA] ERROR: RF finish wait timeout (AUX stayed LOW)\r\n");
        return HAL_TIMEOUT;
    }
#endif

    LORA_LOG("[LORA] TX completed successfully\r\n");
    return HAL_OK;
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  if (LORA_SetNormalMode() != HAL_OK)
   {

   }

   const char *msg = "HELLO_FROM_F072\r\n";
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
      LORA_Send((uint8_t*)msg, strlen(msg));
      HAL_Delay(2000);
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_USART1|RCC_PERIPHCLK_USART2;
  PeriphClkInit.Usart1ClockSelection = RCC_USART1CLKSOURCE_PCLK1;
  PeriphClkInit.Usart2ClockSelection = RCC_USART2CLKSOURCE_PCLK1;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 9600;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  huart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, LD2_Pin|GPIO_PIN_8, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : LD2_Pin PA8 */
  GPIO_InitStruct.Pin = LD2_Pin|GPIO_PIN_8;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : PB10 */
  GPIO_InitStruct.Pin = GPIO_PIN_10;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : PB4 */
  GPIO_InitStruct.Pin = GPIO_PIN_4;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
