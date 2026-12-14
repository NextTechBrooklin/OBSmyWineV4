/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32wbxx_hal.h"
#include "app_conf.h"
#include "app_entry.h"
#include "app_common.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);
void MX_LPUART1_UART_Init(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define myADC hadc1
#define myTimer hlptim1
#define BAT_DIV_Pin GPIO_PIN_3
#define BAT_DIV_GPIO_Port GPIOC
#define TEMP_BRD_Pin GPIO_PIN_2
#define TEMP_BRD_GPIO_Port GPIOC
#define BAT_ON_OFF_Pin GPIO_PIN_10
#define BAT_ON_OFF_GPIO_Port GPIOC
#define TP2_Pin GPIO_PIN_11
#define TP2_GPIO_Port GPIOC
#define PWR_GOOD_Pin GPIO_PIN_12
#define PWR_GOOD_GPIO_Port GPIOC
#define PWR_GOOD_EXTI_IRQn EXTI15_10_IRQn
#define BAT_EOC_Pin GPIO_PIN_6
#define BAT_EOC_GPIO_Port GPIOC
#define BAT_EOC_EXTI_IRQn EXTI9_5_IRQn
#define DEBUG_LED_Pin GPIO_PIN_0
#define DEBUG_LED_GPIO_Port GPIOB
#define TEMP_ON_OFF_Pin GPIO_PIN_5
#define TEMP_ON_OFF_GPIO_Port GPIOC
#define TEMP_WINE_Pin GPIO_PIN_4
#define TEMP_WINE_GPIO_Port GPIOC
#define GRN_LED_Pin GPIO_PIN_15
#define GRN_LED_GPIO_Port GPIOD

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
