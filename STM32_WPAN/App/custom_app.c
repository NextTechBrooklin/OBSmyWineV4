/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    App/custom_app.c
  * @author  MCD Application Team
  * @brief   Custom Example Application (Server)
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

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "app_common.h"
#include "dbg_trace.h"
#include "ble.h"
#include "custom_app.h"
#include "custom_stm.h"
#include "stm32_seq.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "math.h"
#include "stdbool.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
typedef struct
{
  /* OBSService */
  uint8_t               Winetemp_Notification_Status;
  uint8_t               Devicetemp_Notification_Status;
  /* Batt */
  uint8_t               Batper_Notification_Status;
  uint8_t               Chargepercent_Notification_Status;
  /* Utility */
  uint8_t               Eoc_Notification_Status;
  uint8_t               Pwr_gd_Notification_Status;
  /* Extra */
  /* USER CODE BEGIN CUSTOM_APP_Context_t */

  /* USER CODE END CUSTOM_APP_Context_t */

  uint16_t              ConnectionHandle;
} Custom_App_Context_t;

/* USER CODE BEGIN PTD */


/* USER CODE END PTD */

/* Private defines ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
void OBSTransmit(void);
bool OBSADCTask(void);
static HAL_StatusTypeDef ADC_ReadChannel(uint32_t channel, uint16_t *result);
static void ADC_Recalibrate(void);
float CalcNTCTemp(uint16_t);
float CalcMCP9701(uint16_t sample);
uint8_t CalcBattery(uint16_t sample);
//uint8_t CalcChargePercent(uint16_t sample);
float wineTempEstimater(float sensor);
/* USER CODE END PD */

/* Private macros -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
#define OBSVERSION "Wine_UV_7.2.11.10"

#define ADC_DISCARD_COUNT   2		// conversions thrown away after a channel switch
#define ADC_SAMPLE_COUNT    6		// sorted, min and max dropped, middle 4 averaged
#define ADC_MAX_RETRIES     2		// extra attempts allowed per channel for failed conversions
#define ADC_POLL_TIMEOUT_MS 10
#define ADC_RECAL_CYCLES    450		// recalibrate the ADC about once an hour (450 x 8 sec)

#define BAT_ADC_MIN         1862	// 3.00 V, anything lower is not a real cell reading
#define BAT_ADC_MAX         2700	// 4.35 V, anything higher is not a real cell reading

#define CHARGE_TICK_MS      8000U
#define SOC_INCREMENT_PCT   0.075f
#define SOC_MAX_CHARGING    99.0f
#define SOC_FULL            100.0f
#define SOC_MIN             10.0f
#define SOC_MAX_DROP_PER_TICK 1.0f	// discharge SOC can fall at most 1% per update
#define SOC_MAX_RISE_PER_TICK 0.15f	// charging SOC can rise at most 0.15% per update (~68%/hour)

static float  g_soc = 0.0f;
static uint32_t g_charge_tick_accum_ms = 0;
float soc;
float batVoltage;

/* Call once at power-on before the first SOC_Update. */
void SOC_Init(float voltage_v, int pg, int stat);

/* Advance the state machine by one tick; returns updated SOC (0.0 - 100.0 %). */
float SOC_Update(float voltage_v, int pg, int stat, uint32_t delta_ms);

/* Read current SOC without advancing the machine. */
float SOC_Get(void);

static float lerp_f(float x, float x0, float x1, float y0, float y1);
static float clampf(float v, float lo, float hi);
static float charging_floor_soc(float v);
static float discharge_soc(float v);
float BatterySoc_AdcVolts(uint16_t raw_adc);



/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/**
 * START of Section BLE_APP_CONTEXT
 */

static Custom_App_Context_t Custom_App_Context;

/**
 * END of Section BLE_APP_CONTEXT
 */

uint8_t UpdateCharData[512];
uint8_t NotifyCharData[512];
uint16_t Connection_Handle;
/* USER CODE BEGIN PV */
extern uint16_t OBSADCValues[3];
extern ADC_HandleTypeDef hadc1;
extern uint8_t OBSConnectFlag;
extern volatile uint8_t chargeEdgeFlag;
extern uint8_t batPercentage;
extern float deviceTemp;
extern uint8_t timeInterval;
extern float wineTemp;
uint8_t restartMonitor = 0;
uint8_t socInited = 0;				// set once SOC_Init has run on a valid battery reading
uint16_t adcRecalCount = 0;

// TEST: diagnostic counters, sent on the INRANGE characteristic. Remove before release.
uint16_t adcConvErrors = 0;			// conversions that failed (not HAL_OK)
uint16_t batOutOfRange = 0;			// battery readings rejected as outside BAT_ADC_MIN..BAT_ADC_MAX

//uint8_t testValue = 0;
//uint16_t testCount = 0;
//uint8_t * ptrTestValue = &testValue;
uint8_t * ptrData = &UpdateCharData[0];

typedef union U1{uint8_t bytes[4]; float value;}CONV_FL_BT;
CONV_FL_BT myData;

typedef union U2{uint8_t bytes[4]; uint16_t value;}CONV_INT_BT;
CONV_INT_BT myIntData;

uint8_t powerGood = 0;
uint8_t prevPowerGood = 1;
uint8_t EOCStat = 0;
uint32_t chargeTime = 0;
uint8_t chargePer = 0;

#define LED_BLINK_CYCLES	3U		// GRN_LED blinks once every 3 OBSTask calls
#define TRANSMIT_CYCLES		6U		// OBSTransmit runs once every 6 OBSTask calls
static uint8_t ledCycleCount = 0;
static uint8_t txCycleCount = 0;
typedef struct
{
    uint16_t millivolts;
    uint8_t percent;
} VoltageSocPoint;

//static bool     s_in_cv       = false;
//static uint32_t s_cv_start_s  = 0u;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
/* OBSService */
/* Batt */
/* Utility */
/* Extra */
/* OBSService */
/* Batt */
/* Utility */
/* Extra */

/* USER CODE BEGIN PFP */
void OBSTask(void){
	// latch the edge flag once so the delay and the transmit decision agree
	bool edgeEvent = (chargeEdgeFlag != 0);
	bool blink = (++ledCycleCount >= LED_BLINK_CYCLES);
	if(blink){
		ledCycleCount = 0;
	}

	// power up the temp sensor and battery divider for this cycle
	HAL_GPIO_WritePin(TEMP_ON_OFF_GPIO_Port, TEMP_ON_OFF_Pin, GPIO_PIN_RESET);
	HAL_GPIO_WritePin(BAT_ON_OFF_GPIO_Port, BAT_ON_OFF_Pin, GPIO_PIN_RESET);
	if(blink){
		HAL_GPIO_WritePin(GRN_LED_GPIO_Port, GRN_LED_Pin, GPIO_PIN_SET);
	}

	if(edgeEvent){
		// PWR_GOOD/BAT_EOC edge: PWR_GOOD changes before BAT_EOC, wait 100msec for both to settle
		HAL_Delay(100);
		chargeEdgeFlag = 0;
	}
	else{
		// after a wake up wait for 20msec for ADC and reference to settle
		HAL_Delay(20);
	}

	powerGood = HAL_GPIO_ReadPin(PWR_GOOD_GPIO_Port, PWR_GOOD_Pin);
	EOCStat = HAL_GPIO_ReadPin(BAT_EOC_GPIO_Port, BAT_EOC_Pin);

	// a bad battery reading skips the SOC update this cycle, chargePer keeps its last value
	if(OBSADCTask()){
		batVoltage = BatterySoc_AdcVolts(OBSADCValues[2]);
		if(!socInited){
			SOC_Init(batVoltage, powerGood, EOCStat);
			socInited = 1;
		}
		chargePer =  (uint16_t)SOC_Update(batVoltage, powerGood, EOCStat, CHARGE_TICK_MS);
	}

	// transmit every TRANSMIT_CYCLES calls, or right away on a PWR_GOOD/BAT_EOC edge
	if(++txCycleCount >= TRANSMIT_CYCLES || edgeEvent){
		txCycleCount = 0;
		OBSTransmit();
	}

	HAL_GPIO_WritePin(GRN_LED_GPIO_Port, GRN_LED_Pin, GPIO_PIN_RESET);
	// power down the temp sensor and battery divider until the next cycle
	HAL_GPIO_WritePin(TEMP_ON_OFF_GPIO_Port, TEMP_ON_OFF_Pin, GPIO_PIN_SET);
	HAL_GPIO_WritePin(BAT_ON_OFF_GPIO_Port, BAT_ON_OFF_Pin, GPIO_PIN_SET);
}

void OBSTransmit(void){

	myData.value = wineTemp;
	UpdateCharData[0] = myData.bytes[0];
	UpdateCharData[1] = myData.bytes[1];
	UpdateCharData[2] = myData.bytes[2];
	UpdateCharData[3] = myData.bytes[3];
	Custom_STM_App_Update_Char(CUSTOM_STM_WINETEMP, ptrData);

	myData.value = deviceTemp;
	UpdateCharData[0] = myData.bytes[0];
	UpdateCharData[1] = myData.bytes[1];
	UpdateCharData[2] = myData.bytes[2];
	UpdateCharData[3] = myData.bytes[3];
	Custom_STM_App_Update_Char(CUSTOM_STM_DEVICETEMP, ptrData);

	// TEST: INRANGE carries the ADC diagnostic counters, each capped at 15. Restore to 1 before release.
	// high nibble = failed conversions, low nibble = out of range battery readings
	UpdateCharData[0] = (uint8_t)(((adcConvErrors > 15 ? 15 : adcConvErrors) << 4) |
								   (batOutOfRange > 15 ? 15 : batOutOfRange));
	Custom_STM_App_Update_Char(CUSTOM_STM_INRANGE, ptrData);

	sprintf((char*)UpdateCharData, OBSVERSION );
	Custom_STM_App_Update_Char(CUSTOM_STM_SOFTVERSION, ptrData);

	UpdateCharData[0] = EOCStat ;
	Custom_STM_App_Update_Char(CUSTOM_STM_EOC, ptrData);

	UpdateCharData[0] = powerGood;
	Custom_STM_App_Update_Char(CUSTOM_STM_PWR_GD, ptrData);

//	UpdateCharData[0] = chargePer;
//	Custom_STM_App_Update_Char(CUSTOM_STM_CHARGEPERCENT, ptrData);

	UpdateCharData[0] = chargePer;
	Custom_STM_App_Update_Char(CUSTOM_STM_BATPER, ptrData);

}




// Read one ADC channel: throw away the first conversions after the channel switch,
// take ADC_SAMPLE_COUNT good samples, drop the min and max and average the rest.
// Failed conversions are retried and never used. Returns HAL_ERROR if not enough good samples.
static HAL_StatusTypeDef ADC_ReadChannel(uint32_t channel, uint16_t *result){

	uint16_t samples[ADC_SAMPLE_COUNT];
	uint8_t count = 0;
	uint8_t failures = 0;
	uint32_t sum = 0;

	ADC_ChannelConfTypeDef sConfig = {0};
	sConfig.Channel = channel;
	sConfig.Rank = ADC_REGULAR_RANK_1;
 	sConfig.SamplingTime =  ADC_SAMPLETIME_247CYCLES_5 ;
	sConfig.SingleDiff = ADC_SINGLE_ENDED;
	sConfig.OffsetNumber = ADC_OFFSET_NONE;
	sConfig.Offset = 0;
	if (HAL_ADC_ConfigChannel(&myADC, &sConfig) != HAL_OK)
	{
	  Error_Handler();
	}

	// throw away the first conversions to let the input settle after the channel switch
	for (int i = 0; i < ADC_DISCARD_COUNT; i++) {
		if (HAL_ADC_Start(&myADC) == HAL_OK && HAL_ADC_PollForConversion(&myADC, ADC_POLL_TIMEOUT_MS) == HAL_OK) {
			HAL_ADC_GetValue(&myADC);
		}
		else {
			HAL_ADC_Stop(&myADC);
		}
	}

	while (count < ADC_SAMPLE_COUNT) {
		if (HAL_ADC_Start(&myADC) == HAL_OK && HAL_ADC_PollForConversion(&myADC, ADC_POLL_TIMEOUT_MS) == HAL_OK) {
			samples[count++] = (uint16_t)HAL_ADC_GetValue(&myADC);
		}
		else {
			HAL_ADC_Stop(&myADC);			// clear the failed conversion before trying again
			adcConvErrors++;
			if (++failures > ADC_MAX_RETRIES) {
				return HAL_ERROR;
			}
		}
	}

	// sort so the min and max can be dropped
	for (int i = 1; i < ADC_SAMPLE_COUNT; i++) {
		uint16_t v = samples[i];
		int j = i - 1;
		while (j >= 0 && samples[j] > v) {
			samples[j + 1] = samples[j];
			j--;
		}
		samples[j + 1] = v;
	}

	for (int i = 1; i < ADC_SAMPLE_COUNT - 1; i++) {
		sum += samples[i];
	}
	*result = (uint16_t)(sum / (ADC_SAMPLE_COUNT - 2));
	return HAL_OK;
}

// Calibration drifts with temperature, so redo it periodically. The ADC is disabled by the
// calibration and re-enabled by the next HAL_ADC_Start.
static void ADC_Recalibrate(void){
	HAL_ADC_Stop(&myADC);
	HAL_ADCEx_Calibration_Start(&myADC, ADC_SINGLE_ENDED);
}

// Returns true if the battery reading is valid. OBSADCValues[2] is only updated on a valid reading,
// so on false it still holds the last good value.
bool OBSADCTask(void){
// OBSADCValues [0] = wine,  [1] = board temp, [2] battery voltage

	uint16_t value;
	bool batValid = false;

	// TEMP_ON_OFF / BAT_ON_OFF are driven by the caller (OBSTask, Custom_APP_Init)
	if (++adcRecalCount >= ADC_RECAL_CYCLES) {
		adcRecalCount = 0;
		ADC_Recalibrate();
	}

	if (ADC_ReadChannel(ADC_CHANNEL_3, &value) == HAL_OK) {		// channel 3 is the board temperature
		OBSADCValues[1] = value;
	}

	if (ADC_ReadChannel(ADC_CHANNEL_4, &value) == HAL_OK) {		// channel 4 is the battery voltage divided by 2
		if (value >= BAT_ADC_MIN && value <= BAT_ADC_MAX) {
			OBSADCValues[2] = value;
			batValid = true;
		}
		else {
			batOutOfRange++;
		}
	}

	if (ADC_ReadChannel(ADC_CHANNEL_13, &value) == HAL_OK) {	// channel 13 is the thermister voltage
		OBSADCValues[0] = value;
	}

	wineTemp = CalcNTCTemp(OBSADCValues[0]);
	deviceTemp = CalcMCP9701(OBSADCValues[1]);

	return batValid;
}







// *************************************************************** support functions
float CalcNTCTemp(uint16_t sample){
//#define A1 0.003354f
//#define B1 0.000257f
//#define C1 0.00000261f
//#define D1 0.0000000633f
//#define R25 10000.0f
#define R12_DIV 47000.0f
#define Ro 10000
#define To (25.0f+273.15f)
#define BETA 3775.0f
float temp;
float R;
float VADC;

	VADC = sample * 3.3f / 4095.0f;
	R = (VADC * R12_DIV)/(3.3f-VADC);
	temp = 1.0f/(1.0f/To + 1/BETA*log(R/Ro));
	temp = temp -273.15f;
	temp = wineTempEstimater(temp);
	return(temp);
}



float CalcMCP9701(uint16_t sample){
#define T0 0.400f
#define TC 0.0195f
	// resistor divider is not installed
#define RB 100000.0f
#define RT 22000.0f
float temp;
float VADC;

	VADC = (sample *3.3f / 4095.0f);
	temp = (VADC-T0)/TC;
	return(temp);
}


//uint8_t CalcBattery(uint16_t sample){
//uint8_t percentage;
//float VADC;
//uint16_t batmV;
//
//	VADC = sample * 3.3f / 4095.0f;
//	VADC = (VADC * 2.0f);
//	VADC = VADC*1000;
//	batmV = (uint16_t)VADC;

//	percentage = 100 - percentage;
//	return(percentage);
//}


/* USER CODE END PFP */

/* Functions Definition ------------------------------------------------------*/
void Custom_STM_App_Notification(Custom_STM_App_Notification_evt_t *pNotification)
{
  /* USER CODE BEGIN CUSTOM_STM_App_Notification_1 */

  /* USER CODE END CUSTOM_STM_App_Notification_1 */
  switch (pNotification->Custom_Evt_Opcode)
  {
    /* USER CODE BEGIN CUSTOM_STM_App_Notification_Custom_Evt_Opcode */

    /* USER CODE END CUSTOM_STM_App_Notification_Custom_Evt_Opcode */

    /* OBSService */
    case CUSTOM_STM_WINETEMP_READ_EVT:
      /* USER CODE BEGIN CUSTOM_STM_WINETEMP_READ_EVT */

      /* USER CODE END CUSTOM_STM_WINETEMP_READ_EVT */
      break;

    case CUSTOM_STM_WINETEMP_NOTIFY_ENABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_WINETEMP_NOTIFY_ENABLED_EVT */

      /* USER CODE END CUSTOM_STM_WINETEMP_NOTIFY_ENABLED_EVT */
      break;

    case CUSTOM_STM_WINETEMP_NOTIFY_DISABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_WINETEMP_NOTIFY_DISABLED_EVT */

      /* USER CODE END CUSTOM_STM_WINETEMP_NOTIFY_DISABLED_EVT */
      break;

    case CUSTOM_STM_DEVICETEMP_READ_EVT:
      /* USER CODE BEGIN CUSTOM_STM_DEVICETEMP_READ_EVT */

      /* USER CODE END CUSTOM_STM_DEVICETEMP_READ_EVT */
      break;

    case CUSTOM_STM_DEVICETEMP_NOTIFY_ENABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_DEVICETEMP_NOTIFY_ENABLED_EVT */

      /* USER CODE END CUSTOM_STM_DEVICETEMP_NOTIFY_ENABLED_EVT */
      break;

    case CUSTOM_STM_DEVICETEMP_NOTIFY_DISABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_DEVICETEMP_NOTIFY_DISABLED_EVT */

      /* USER CODE END CUSTOM_STM_DEVICETEMP_NOTIFY_DISABLED_EVT */
      break;

    case CUSTOM_STM_INRANGE_READ_EVT:
      /* USER CODE BEGIN CUSTOM_STM_INRANGE_READ_EVT */

      /* USER CODE END CUSTOM_STM_INRANGE_READ_EVT */
      break;

    case CUSTOM_STM_INRANGE_WRITE_EVT:
      /* USER CODE BEGIN CUSTOM_STM_INRANGE_WRITE_EVT */

      /* USER CODE END CUSTOM_STM_INRANGE_WRITE_EVT */
      break;

    /* Batt */
    case CUSTOM_STM_BATPER_READ_EVT:
      /* USER CODE BEGIN CUSTOM_STM_BATPER_READ_EVT */

      /* USER CODE END CUSTOM_STM_BATPER_READ_EVT */
      break;

    case CUSTOM_STM_BATPER_NOTIFY_ENABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_BATPER_NOTIFY_ENABLED_EVT */

      /* USER CODE END CUSTOM_STM_BATPER_NOTIFY_ENABLED_EVT */
      break;

    case CUSTOM_STM_BATPER_NOTIFY_DISABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_BATPER_NOTIFY_DISABLED_EVT */

      /* USER CODE END CUSTOM_STM_BATPER_NOTIFY_DISABLED_EVT */
      break;

    case CUSTOM_STM_CHARGEPERCENT_READ_EVT:
      /* USER CODE BEGIN CUSTOM_STM_CHARGEPERCENT_READ_EVT */

      /* USER CODE END CUSTOM_STM_CHARGEPERCENT_READ_EVT */
      break;

    case CUSTOM_STM_CHARGEPERCENT_NOTIFY_ENABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_CHARGEPERCENT_NOTIFY_ENABLED_EVT */

      /* USER CODE END CUSTOM_STM_CHARGEPERCENT_NOTIFY_ENABLED_EVT */
      break;

    case CUSTOM_STM_CHARGEPERCENT_NOTIFY_DISABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_CHARGEPERCENT_NOTIFY_DISABLED_EVT */

      /* USER CODE END CUSTOM_STM_CHARGEPERCENT_NOTIFY_DISABLED_EVT */
      break;

    /* Utility */
    case CUSTOM_STM_SOFTVERSION_READ_EVT:
      /* USER CODE BEGIN CUSTOM_STM_SOFTVERSION_READ_EVT */

      /* USER CODE END CUSTOM_STM_SOFTVERSION_READ_EVT */
      break;

    case CUSTOM_STM_EOC_READ_EVT:
      /* USER CODE BEGIN CUSTOM_STM_EOC_READ_EVT */

      /* USER CODE END CUSTOM_STM_EOC_READ_EVT */
      break;

    case CUSTOM_STM_EOC_NOTIFY_ENABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_EOC_NOTIFY_ENABLED_EVT */

      /* USER CODE END CUSTOM_STM_EOC_NOTIFY_ENABLED_EVT */
      break;

    case CUSTOM_STM_EOC_NOTIFY_DISABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_EOC_NOTIFY_DISABLED_EVT */

      /* USER CODE END CUSTOM_STM_EOC_NOTIFY_DISABLED_EVT */
      break;

    case CUSTOM_STM_PWR_GD_NOTIFY_ENABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_PWR_GD_NOTIFY_ENABLED_EVT */

      /* USER CODE END CUSTOM_STM_PWR_GD_NOTIFY_ENABLED_EVT */
      break;

    case CUSTOM_STM_PWR_GD_NOTIFY_DISABLED_EVT:
      /* USER CODE BEGIN CUSTOM_STM_PWR_GD_NOTIFY_DISABLED_EVT */

      /* USER CODE END CUSTOM_STM_PWR_GD_NOTIFY_DISABLED_EVT */
      break;

    case CUSTOM_STM_MON_START_WRITE_EVT:
      /* USER CODE BEGIN CUSTOM_STM_MON_START_WRITE_EVT */
    	restartMonitor = 1;
      /* USER CODE END CUSTOM_STM_MON_START_WRITE_EVT */
      break;

    /* Extra */
    case CUSTOM_STM_TIMEINTERVAL_READ_EVT:
      /* USER CODE BEGIN CUSTOM_STM_TIMEINTERVAL_READ_EVT */

      /* USER CODE END CUSTOM_STM_TIMEINTERVAL_READ_EVT */
      break;

    case CUSTOM_STM_TIMEINTERVAL_WRITE_NO_RESP_EVT:
      /* USER CODE BEGIN CUSTOM_STM_TIMEINTERVAL_WRITE_NO_RESP_EVT */

      /* USER CODE END CUSTOM_STM_TIMEINTERVAL_WRITE_NO_RESP_EVT */
      break;

    case CUSTOM_STM_OTA_WRITE_NO_RESP_EVT:
      /* USER CODE BEGIN CUSTOM_STM_OTA_WRITE_NO_RESP_EVT */
    	*(uint32_t*)SRAM1_BASE = *(uint32_t*)pNotification->DataTransfered.pPayload;
    	NVIC_SystemReset();
      /* USER CODE END CUSTOM_STM_OTA_WRITE_NO_RESP_EVT */
      break;

    case CUSTOM_STM_NOTIFICATION_COMPLETE_EVT:
      /* USER CODE BEGIN CUSTOM_STM_NOTIFICATION_COMPLETE_EVT */

      /* USER CODE END CUSTOM_STM_NOTIFICATION_COMPLETE_EVT */
      break;

    default:
      /* USER CODE BEGIN CUSTOM_STM_App_Notification_default */

      /* USER CODE END CUSTOM_STM_App_Notification_default */
      break;
  }
  /* USER CODE BEGIN CUSTOM_STM_App_Notification_2 */

  /* USER CODE END CUSTOM_STM_App_Notification_2 */
  return;
}

void Custom_APP_Notification(Custom_App_ConnHandle_Not_evt_t *pNotification)
{
  /* USER CODE BEGIN CUSTOM_APP_Notification_1 */

  /* USER CODE END CUSTOM_APP_Notification_1 */

  switch (pNotification->Custom_Evt_Opcode)
  {
    /* USER CODE BEGIN CUSTOM_APP_Notification_Custom_Evt_Opcode */

    /* USER CODE END P2PS_CUSTOM_Notification_Custom_Evt_Opcode */
    case CUSTOM_CONN_HANDLE_EVT :
      /* USER CODE BEGIN CUSTOM_CONN_HANDLE_EVT */
    	OBSConnectFlag = 1;
      /* USER CODE END CUSTOM_CONN_HANDLE_EVT */
      break;

    case CUSTOM_DISCON_HANDLE_EVT :
      /* USER CODE BEGIN CUSTOM_DISCON_HANDLE_EVT */
    	OBSConnectFlag = 0;
      /* USER CODE END CUSTOM_DISCON_HANDLE_EVT */
      break;

    default:
      /* USER CODE BEGIN CUSTOM_APP_Notification_default */

      /* USER CODE END CUSTOM_APP_Notification_default */
      break;
  }

  /* USER CODE BEGIN CUSTOM_APP_Notification_2 */

  /* USER CODE END CUSTOM_APP_Notification_2 */

  return;
}

void Custom_APP_Init(void)
{
  /* USER CODE BEGIN CUSTOM_APP_Init */
	// Prime the GATT table before advertising so the first notification is valid
	restartMonitor = 1;						// seed wine temp filter from first real sample

	// power up the temp sensor and battery divider for the priming reads
	HAL_GPIO_WritePin(TEMP_ON_OFF_GPIO_Port, TEMP_ON_OFF_Pin, GPIO_PIN_RESET);
	HAL_GPIO_WritePin(BAT_ON_OFF_GPIO_Port, BAT_ON_OFF_Pin, GPIO_PIN_RESET);

	HAL_Delay(20);							// ADC settle, same as OBSTask
	powerGood = HAL_GPIO_ReadPin(PWR_GOOD_GPIO_Port, PWR_GOOD_Pin);
	EOCStat = HAL_GPIO_ReadPin(BAT_EOC_GPIO_Port, BAT_EOC_Pin);

	// retry a few times so SOC starts from a valid battery reading,
	// if none is valid OBSTask runs SOC_Init on the first valid one
	for (int i = 0; i < 3; i++) {
		if (OBSADCTask()) {
			batVoltage = BatterySoc_AdcVolts(OBSADCValues[2]);
			SOC_Init(batVoltage, powerGood, EOCStat);
			socInited = 1;
			chargePer = (uint16_t)SOC_Update(batVoltage, powerGood, EOCStat, CHARGE_TICK_MS);
			break;
		}
		HAL_Delay(10);
	}

	OBSTransmit();

	// idle state is high between OBSTask calls
	HAL_GPIO_WritePin(TEMP_ON_OFF_GPIO_Port, TEMP_ON_OFF_Pin, GPIO_PIN_SET);
	HAL_GPIO_WritePin(BAT_ON_OFF_GPIO_Port, BAT_ON_OFF_Pin, GPIO_PIN_SET);
  /* USER CODE END CUSTOM_APP_Init */
  return;
}

/* USER CODE BEGIN FD */

/* USER CODE END FD */

/*************************************************************
 *
 * LOCAL FUNCTIONS
 *
 *************************************************************/

/* OBSService */

/* Batt */

/* Utility */

/* Extra */
/* OBSService */

/* Batt */

/* Utility */

/* Extra */

/* USER CODE BEGIN FD_LOCAL_FUNCTIONS*/


float BatterySoc_AdcVolts(uint16_t raw_adc)
{
    /* V_bat (mV) = raw_adc * 3300 * 2 / 4096   (max 27 033 600, no overflow) */
    return ((float)raw_adc * 3.3f * 2.0f) / 4096.0f;
}

static float lerp_f(float x, float x0, float x1, float y0, float y1)
{
    return y0 + (y1 - y0) * (x - x0) / (x1 - x0);
}

static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float charging_floor_soc(float v)
{
    if (v < 3.85f) return 10.0f;
    if (v < 3.95f) return lerp_f(v, 3.85f, 3.95f, 15.0f, 40.0f);
    if (v < 4.05f) return lerp_f(v, 3.95f, 4.05f, 40.0f, 70.0f);
    if (v < 4.1f)  return lerp_f(v, 4.05f, 4.1f,  70.0f, 80.0f);
    return 80.0f;
}

static float discharge_soc(float v)
{
    if (v > 4.1f)    return 100.0f;
    if (v >= 4.025f) return lerp_f(v, 4.025f, 4.1f,   80.0f, 100.0f);
    if (v >= 3.95f)  return lerp_f(v, 3.95f,  4.025f, 55.0f,  80.0f);
    if (v >= 3.9f)   return lerp_f(v, 3.9f,   3.95f,  30.0f,  55.0f);
    if (v >= 3.85f)  return lerp_f(v, 3.85f,  3.9f,   10.0f,  30.0f);
    return 10.0f;
}


void SOC_Init(float voltage_v, int pg, int stat)
{
    g_charge_tick_accum_ms = 0;

    if (pg && !stat) {
        g_soc = SOC_FULL;                    /* charge already complete */
    } else if (!pg && !stat) {
        g_soc = charging_floor_soc(voltage_v); /* mid-charge            */
    } else {
        g_soc = discharge_soc(voltage_v);      /* on battery            */
    }
}

float SOC_Update(float voltage_v, int pg, int stat, uint32_t delta_ms)
{
	   float new_soc = g_soc;

	    if (!pg && !stat) {
	        /* CHARGING — PG=LOW, STAT=LOW */
	        /* charging_floor_soc() is 80 % at 4.1 V and above */
	        float target = charging_floor_soc(voltage_v);
	        if (g_soc < target) {
	            /* climb toward the voltage floor, at most SOC_MAX_RISE_PER_TICK per update, */
	            /* so the voltage jump when the charger is plugged in cannot latch a high SOC */
	            float highest = g_soc + SOC_MAX_RISE_PER_TICK;
	            new_soc = (target < highest) ? target : highest;
	            g_charge_tick_accum_ms = 0;
	        } else if (voltage_v >= 4.1f) {
	            /* 4.1 V and above: add 0.075 % per completed 8-second tick, cap at 99 % */
	            g_charge_tick_accum_ms += delta_ms;
	            while (g_charge_tick_accum_ms >= CHARGE_TICK_MS &&
	                   new_soc < SOC_MAX_CHARGING) {
	                g_charge_tick_accum_ms -= CHARGE_TICK_MS;
	                new_soc += SOC_INCREMENT_PCT;
	            }
	            new_soc = clampf(new_soc, g_soc, SOC_MAX_CHARGING);
	        } else {
	            /* below 4.1 V and already at or above the floor: hold, SOC is non-decreasing */
	            new_soc = g_soc;
	            g_charge_tick_accum_ms = 0;
	        }

	    } else if (!pg && stat) {
	        /* CHARGE COMPLETE — PG=LOW, STAT=HIGH */
	        new_soc = SOC_FULL;
	        g_charge_tick_accum_ms = 0;

	    } else {
	        /* DISCHARGING — charger absent (PG=HIGH); SOC is non-increasing */
	        /* and falls at most SOC_MAX_DROP_PER_TICK per update so one low reading cannot latch it */
	        float mapped = discharge_soc(voltage_v);
	        float lowest = g_soc - SOC_MAX_DROP_PER_TICK;
	        if (mapped < lowest) mapped = lowest;
	        new_soc = (mapped < g_soc) ? mapped : g_soc;
	        g_charge_tick_accum_ms = 0;
	    }

	    g_soc = clampf(new_soc, SOC_MIN, SOC_FULL);
	    return g_soc;
}






#define ALPHA 0.0086f
float prevTemp = 200;

float wineTempEstimater(float sensor){
static uint8_t connected = 0;
float temp;

	if(restartMonitor == 1){
		prevTemp = sensor;
		restartMonitor = 0;
	}

	if(OBSConnectFlag == 1){
		if(connected == 0){
			connected = 1;
			prevTemp = sensor;
		}
	}
	else
		connected = 0;


	temp = prevTemp + ALPHA * (sensor-prevTemp);
	prevTemp = temp;
	return(temp);
}

/* USER CODE END FD_LOCAL_FUNCTIONS*/
