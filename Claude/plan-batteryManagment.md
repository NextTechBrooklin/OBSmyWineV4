# Plan: create `Claude/batteryManagment.md`

## Context
You asked for one document that explains how battery charging and discharging work in the OBS_Wine firmware (v11.07, branch `ble-conn-param-power`). Plan mode only lets me write this plan file, so the full document text is drafted below.

**When you approve, I will make exactly one change:** create the new file `C:\Aloe\ST\Repos2\OBS_Wine\Claude\batteryManagment.md` with the text below, and copy this plan into `Claude\` too. No source file is touched. Nothing is committed.

Sources read: `STM32_WPAN/App/custom_app.c`, `Core/Src/main.c`, `Core/Inc/main.h`, `Core/Src/stm32wbxx_it.c`, `Core/Src/stm32wbxx_hal_msp.c`, `debugPlan.md`.

---

## Document content (`Claude/batteryManagment.md`)

# Battery management: charging and discharging

Firmware version `Wine_UV_7.2.11.07`. Almost all battery code is in `STM32_WPAN/App/custom_app.c`. The timer, GPIO and interrupt setup is in `Core/Src/main.c`.

> **SOC scaling (2026-11-14):** **3.85 V and below = 10 %.** There is no lower voltage threshold. Nothing below 3.85 V is monitored or reported separately. The SOC tables in sections 5.1 and 5.3 show this scaling. The v11.07 code still needs the changes in `Claude/changes.md` to match.

## 1. Hardware signals

| Signal | Pin | Direction | Meaning |
|---|---|---|---|
| `PWR_GOOD` (PG) | PC12 | Input, pull-up, EXTI on both edges (EXTI15_10) | **LOW** = external (USB) power present. **HIGH** = running on the battery. |
| `BAT_EOC` (STAT) | PC6 | Input, pull-up, EXTI on both edges (EXTI9_5) | With PG LOW: **LOW** = charging, **HIGH** = charge complete. |
| `BAT_ON_OFF` | PC10 | Output | Driven **LOW** to switch on the battery voltage divider for a measurement, **HIGH** between measurements to save current. |
| `TEMP_ON_OFF` | PC5 | Output | Same scheme for the temperature sensors. |
| ADC1 channel 4 | — | Analog | Battery voltage ÷ 2 (resistor divider). |

The charger IC is a separate chip with open-drain PG/STAT outputs (the MCU's pull-ups set the idle level). The firmware does not control charging. It only watches PG/STAT and estimates the state of charge (SOC) to report over BLE.

## 2. When the code runs

- **LPTIM1** runs from LSE (32.768 kHz) ÷ 4 = 8192 Hz, with period 65000 and compare 45000 (`main.c:155`). The compare-match callback fires about every **7.93 s** and queues `OBSTask` through the sequencer (`main.c:575`). The code treats this as an 8 s tick (`CHARGE_TICK_MS = 8000`).
- **PG/STAT edges:** `HAL_GPIO_EXTI_Callback` (`main.c:584`) sets `chargeEdgeFlag = 1` and queues `OBSTask` straight away, so plugging in or unplugging is handled at once instead of waiting for the next tick.
- **Startup:** `Custom_APP_Init()` (`custom_app.c:670`) takes a priming reading so the first BLE values are valid.

## 3. One `OBSTask` cycle (`custom_app.c:191`)

1. Latch `edgeEvent = chargeEdgeFlag`.
2. Drive `BAT_ON_OFF` and `TEMP_ON_OFF` LOW (sensors on). Blink the green LED every 3rd cycle.
3. Wait: **100 ms** after a PG/STAT edge (PG changes before STAT, so both need time to settle), otherwise **20 ms** (lets the ADC, its reference and the divider settle after STOP2 wake-up).
4. Read `powerGood` (PG) and `EOCStat` (STAT).
5. `OBSADCTask()` reads the channels. If the battery reading is valid:
   - `batVoltage = BatterySoc_AdcVolts(OBSADCValues[2])`
   - If SOC has not been set up yet: `SOC_Init(...)`
   - `chargePer = SOC_Update(batVoltage, PG, STAT, 8000)`
   If the battery reading is **not** valid, the SOC update is skipped and `chargePer` keeps its last value.
6. Call `OBSTransmit()` every **6th cycle** (about 47 s), or right away on a PG/STAT edge.
7. LED off. Drive `BAT_ON_OFF` and `TEMP_ON_OFF` HIGH (sensors off).

## 4. Measuring the battery voltage

### `ADC_ReadChannel()` (`custom_app.c:286`)
- Sets up the channel with a 247.5-cycle sample time (good for the high-impedance divider).
- Throws away the first **2** conversions after the channel switch (`ADC_DISCARD_COUNT`).
- Takes **6** good samples (`ADC_SAMPLE_COUNT`). Each conversion must return `HAL_OK` within 10 ms. A failed conversion is stopped, counted in `adcConvErrors`, and retried. After more than 2 failures (`ADC_MAX_RETRIES`) the function returns `HAL_ERROR`.
- Sorts the 6 samples, drops the lowest and highest, and averages the middle 4 (a trimmed mean, so one bad sample cannot pull the result).

### `OBSADCTask()` (`custom_app.c:355`)
- Every 450 calls (about 1 hour) it runs `ADC_Recalibrate()`, because ADC calibration drifts with temperature. The first calibration is done at boot (`main.c:143`).
- Reads ch3 (board temperature), then **ch4 (battery)**, then ch13 (wine thermistor).
- The battery value is only accepted if it is between `BAT_ADC_MIN = 1862` (3.00 V) and `BAT_ADC_MAX = 2700` (4.35 V). Values outside this range are counted in `batOutOfRange` and rejected, and `OBSADCValues[2]` keeps its last good value.
- Returns `true` only when the battery reading was valid.

### Converting to volts: `BatterySoc_AdcVolts()` (`custom_app.c:734`)
`V_bat = raw × 3.3 × 2 / 4096` (×2 undoes the divider).

## 5. SOC state machine

SOC is held in `g_soc` (float, %) and always kept between **10 %** (`SOC_MIN`) and **100 %** (`SOC_FULL`).

### Which state applies (`SOC_Update`, `custom_app.c:785`)

| PG | STAT | State | What happens to SOC |
|---|---|---|---|
| LOW | LOW | **Charging** | Can only go up (see 5.1) |
| LOW | HIGH | **Charge complete** | Set to 100 % |
| HIGH | any | **Discharging** (on battery) | Can only go down, at most 1 % per update (see 5.2) |

### 5.1 Charging (PG LOW, STAT LOW)
Voltage alone is a poor guide while charging, because the charger pushes the cell voltage up. Two phases are used:

- **Below 4.1 V (constant-current phase):** `charging_floor_soc(v)` gives a floor value. SOC becomes `max(floor, g_soc)`, so it never goes down.

  | Voltage | SOC |
  |---|---|
  | < 3.85 V | 10 % |
  | 3.85 – 3.95 V | 15 → 40 % (linear) |
  | 3.95 – 4.05 V | 40 → 70 % |
  | 4.05 – 4.10 V | 70 → 80 % |
  | ≥ 4.10 V | 80 % |

  The 4.1 V switch to the constant-voltage phase does not change.

- **4.1 V and above (constant-voltage phase):** the voltage hardly changes, so SOC is driven by time instead. Each 8 s tick adds **0.075 %** (`SOC_INCREMENT_PCT`), capped at **99 %** (`SOC_MAX_CHARGING`). Going from 80 % to 99 % takes about 253 ticks, roughly **33 minutes**. The last 1 % only arrives when the charger reports complete.

### 5.2 Charge complete (PG LOW, STAT HIGH)
SOC jumps to **100 %** and the tick counter is reset.

### 5.3 Discharging (PG HIGH)
`discharge_soc(v)` maps the resting voltage to SOC:

| Voltage | SOC |
|---|---|
| > 4.10 V | 100 % |
| 4.025 – 4.10 V | 80 → 100 % (linear) |
| 3.95 – 4.025 V | 55 → 80 % |
| 3.90 – 3.95 V | 30 → 55 % |
| 3.85 – 3.90 V | 10 → 30 % |
| < 3.85 V | 10 % |

**3.85 V is the bottom of the scale.** Anything at or below it reads 10 %, the same as `SOC_MIN`. No lower voltage is checked.

**Effect of the change:** the tables become twice as steep. One ADC step (about 1.6 mV) is worth up to about 0.8 % SOC instead of 0.4 % (steepest segment: 3.90–3.95 V, 25 % over 50 mV), so reading noise shows up more. The 1 %-per-update limit and the trimmed-mean ADC filter still guard against single bad readings. The device shows 10 % from 3.85 V down. This leaves margin before the cell is really empty.

Two rules guard the result:
- **Only down:** SOC never rises while on battery (avoids jumping back up when the load drops and the voltage recovers).
- **At most 1 % per update** (`SOC_MAX_DROP_PER_TICK`): one low reading, for example voltage sag while the BLE radio transmits, can only cost 1 %. A real drop from 100 % to 10 % therefore shows up over at least 90 updates (about 12 minutes).

The lowest reported value is 10 %. The firmware does not report 0 % and does not shut down on low battery.

### 5.4 Startup: `SOC_Init()` (`custom_app.c:772`)
Runs once, on the first valid battery reading (in `Custom_APP_Init`, which tries 3 times, or else in the first `OBSTask` with a valid reading; `socInited` tracks this):

| PG | STAT | Starting SOC |
|---|---|---|
| HIGH | LOW | 100 % |
| LOW | LOW | `charging_floor_soc(v)` |
| any other | | `discharge_soc(v)` |

`SOC_Update()` is called right after, so the first BLE value is already processed.

## 6. Reporting over BLE (`OBSTransmit`, `custom_app.c:241`)

| Characteristic | Content |
|---|---|
| `CUSTOM_STM_BATPER` | `chargePer`, the SOC as a whole number (decimals cut off) |
| `CUSTOM_STM_PWR_GD` | Raw PG pin level |
| `CUSTOM_STM_EOC` | Raw STAT pin level |
| `CUSTOM_STM_INRANGE` | **Test build only:** high nibble = `adcConvErrors`, low nibble = `batOutOfRange`, each capped at 15. Must go back to `1` before release. |

`CUSTOM_STM_CHARGEPERCENT` exists in the GATT table but is no longer updated (the code is commented out).

## 7. Typical scenarios

- **Plug in USB:** PG falls → EXTI → `OBSTask` runs at once with a 100 ms settle. State becomes Charging. SOC stays where it was or rises to the charging floor. BLE is updated straight away.
- **Charging to full:** SOC follows the floor up to 80 % around 4.1 V, then climbs 0.075 % per tick to 99 %. When STAT goes HIGH → EXTI → 100 % is reported right away.
- **Unplug:** PG rises → Discharging. The voltage settles down from the charge voltage over the next minutes. SOC follows it down, at most 1 % per update.
- **Bad reading:** a failed or out-of-range conversion skips that cycle's SOC update. A low but in-range reading costs at most 1 %.

## 8. Things to know / open points

1. **PG/STAT meaning in `SOC_Init` does not match `SOC_Update`.** `SOC_Init` treats PG HIGH + STAT LOW as "charge complete" (100 %), but `SOC_Update` treats PG HIGH as "on battery". If the device boots on battery with STAT LOW, it starts at 100 %, then falls 1 % per update until it reaches the voltage-based value. (Already noted in `debugPlan.md`.)
2. **Charge time is counted per call, not per real time.** `SOC_Update` is always given 8000 ms, so extra `OBSTask` runs caused by PG/STAT edges each add another 0.075 %. The real tick is 7.93 s, not 8 s. Both effects are small.
3. **Stale comment:** `custom_app.c:792` says "0.05 %" but the constant is 0.075 %.
4. **Charging after full:** if STAT drops back to LOW after a full charge (charger top-off), SOC stays at 100 % because charging can only go up.
5. **Divisor:** battery uses /4096, the temperature routines use /4095. The difference is about 0.02 % and can be ignored.
6. `debugPlan.md` describes the older code (4-sample mean, no drop limit). The fixes it proposed (checked conversions, trimmed mean, discards, 1 %/tick limit, periodic recalibration) are now in the code. Only the `SOC_Init` mismatch in point 1 is still open.
7. **Pending code change:** the tables in this document use 3.85 V = 10 %, with no threshold below 3.85 V. The v11.07 code still needs to be updated to match. See `Claude/changes.md`.

---

## Verification
- Open `Claude/batteryManagment.md` and check that it renders, and that the line references match `custom_app.c` / `main.c` at commit `3d7720e`.
- `git status` should show only the new untracked files under `Claude/`.
