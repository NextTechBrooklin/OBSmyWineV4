/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    App/custom_stm.h
  * @author  MCD Application Team
  * @brief   Header for custom_stm.c module.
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
#ifndef CUSTOM_STM_H
#define CUSTOM_STM_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
typedef enum
{
  /* OBSService */
  CUSTOM_STM_WINETEMP,
  CUSTOM_STM_DEVICETEMP,
  CUSTOM_STM_INRANGE,
  /* Batt */
  CUSTOM_STM_BATPER,
  CUSTOM_STM_CHARGEPERCENT,
  /* Utility */
  CUSTOM_STM_SOFTVERSION,
  CUSTOM_STM_EOC,
  CUSTOM_STM_PWR_GD,
  CUSTOM_STM_MON_START,
  /* Extra */
  CUSTOM_STM_TIMEINTERVAL,
  CUSTOM_STM_OTA,
} Custom_STM_Char_Opcode_t;

typedef enum
{
  /* WineTemp */
  CUSTOM_STM_WINETEMP_READ_EVT,
  CUSTOM_STM_WINETEMP_NOTIFY_ENABLED_EVT,
  CUSTOM_STM_WINETEMP_NOTIFY_DISABLED_EVT,
  /* DeviceTemp */
  CUSTOM_STM_DEVICETEMP_READ_EVT,
  CUSTOM_STM_DEVICETEMP_NOTIFY_ENABLED_EVT,
  CUSTOM_STM_DEVICETEMP_NOTIFY_DISABLED_EVT,
  /* InRange */
  CUSTOM_STM_INRANGE_READ_EVT,
  CUSTOM_STM_INRANGE_WRITE_EVT,
  /* BatPer */
  CUSTOM_STM_BATPER_READ_EVT,
  CUSTOM_STM_BATPER_NOTIFY_ENABLED_EVT,
  CUSTOM_STM_BATPER_NOTIFY_DISABLED_EVT,
  /* CHARGEPERCENT */
  CUSTOM_STM_CHARGEPERCENT_READ_EVT,
  CUSTOM_STM_CHARGEPERCENT_NOTIFY_ENABLED_EVT,
  CUSTOM_STM_CHARGEPERCENT_NOTIFY_DISABLED_EVT,
  /* SoftVersion */
  CUSTOM_STM_SOFTVERSION_READ_EVT,
  /* EOC */
  CUSTOM_STM_EOC_READ_EVT,
  CUSTOM_STM_EOC_NOTIFY_ENABLED_EVT,
  CUSTOM_STM_EOC_NOTIFY_DISABLED_EVT,
  /* PWR_GD */
  CUSTOM_STM_PWR_GD_NOTIFY_ENABLED_EVT,
  CUSTOM_STM_PWR_GD_NOTIFY_DISABLED_EVT,
  /* MON_START */
  CUSTOM_STM_MON_START_WRITE_EVT,
  /* TimeInterval */
  CUSTOM_STM_TIMEINTERVAL_READ_EVT,
  CUSTOM_STM_TIMEINTERVAL_WRITE_NO_RESP_EVT,
  /* OTA */
  CUSTOM_STM_OTA_WRITE_NO_RESP_EVT,
  CUSTOM_STM_NOTIFICATION_COMPLETE_EVT,

  CUSTOM_STM_BOOT_REQUEST_EVT
} Custom_STM_Opcode_evt_t;

typedef struct
{
  uint8_t * pPayload;
  uint8_t   Length;
} Custom_STM_Data_t;

typedef struct
{
  Custom_STM_Opcode_evt_t       Custom_Evt_Opcode;
  Custom_STM_Data_t             DataTransfered;
  uint16_t                      ConnectionHandle;
  uint8_t                       ServiceInstance;
  uint16_t                      AttrHandle;
} Custom_STM_App_Notification_evt_t;

/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
extern uint16_t SizeWinetemp;
extern uint16_t SizeDevicetemp;
extern uint16_t SizeInrange;
extern uint16_t SizeBatper;
extern uint16_t SizeChargepercent;
extern uint16_t SizeSoftversion;
extern uint16_t SizeEoc;
extern uint16_t SizePwr_Gd;
extern uint16_t SizeMon_Start;
extern uint16_t SizeTimeinterval;
extern uint16_t SizeOta;

/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* External variables --------------------------------------------------------*/
/* USER CODE BEGIN EV */

/* USER CODE END EV */

/* Exported macros -----------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions ------------------------------------------------------- */
void SVCCTL_InitCustomSvc(void);
void Custom_STM_App_Notification(Custom_STM_App_Notification_evt_t *pNotification);
tBleStatus Custom_STM_App_Update_Char(Custom_STM_Char_Opcode_t CharOpcode,  uint8_t *pPayload);
tBleStatus Custom_STM_App_Update_Char_Variable_Length(Custom_STM_Char_Opcode_t CharOpcode, uint8_t *pPayload, uint8_t size);
tBleStatus Custom_STM_App_Update_Char_Ext(uint16_t Connection_Handle, Custom_STM_Char_Opcode_t CharOpcode, uint8_t *pPayload);
/* USER CODE BEGIN EF */

/* USER CODE END EF */

#ifdef __cplusplus
}
#endif

#endif /*CUSTOM_STM_H */
