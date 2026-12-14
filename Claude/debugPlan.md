# Battery % drops to 10% while discharging: analysis

> **Superseded (2026-11-14).** This analysis describes the older v11.0x code and its 3.6 V lower threshold. The 3.6 V threshold is being **retired**: SOC now reads 10 % at **3.85 V and below**, and nothing below 3.85 V is monitored (see `Claude/changes.md` and `Claude/batteryManagment.md`). The latch fixes proposed here (checked conversions, trimmed mean, discards, 1 %/tick drop limit) are already in the code. The 3.6 V figures below are kept only as a record of the original bug.

## Context
On battery (not charging), the BLE battery % (`CUSTOM_STM_BATPER`) is correct for a few notifications, then drops to 10% and stays there. This is analysis only. No code has been changed.

## Clarified symptom
The drop happens about 8–10 update cycles after USB is unplugged. LPTIM1 runs from LSE/4 = 8192 Hz with a period of 65000, which gives about 7.9 s per cycle. So the drop comes roughly 65–80 s after unplug. This timing is consistent, which points to a repeatable cause rather than random noise.

Two possible explanations:
- **A. Real voltage relaxation, then latch.** While charging, the charger holds the cell at about 4.1–4.2 V. Once USB is removed, the cell voltage settles toward its true resting voltage over tens of seconds to minutes. `discharge_soc()` follows that drop through its interpolation steps (for example 100 → 80 → 55 → 30). If the resting voltage is below 3.6 V, it lands on exactly 10%, and the one-way ratchet keeps it there. In that case 10% may be a fair reading if the cell is nearly empty. A curve with a hard 10% floor for anything under 3.6 V also makes the drop look like a sudden jump.
- **B. Measurement artefact after the switch to battery power.** Any one reading below 3.6 V gets latched (see below), and it can never recover even if the voltage bounces back.

To tell A from B: note the % for each of the 8–10 notifications, and measure VBAT with a meter once the device shows 10%. If VBAT is still around 3.7 V or higher, it is B. If it is below about 3.6 V, it is A.

## Code path
`OBSTask()` (custom_app.c:169) → `OBSADCTask()` (4-sample average of ADC ch4 into `OBSADCValues[2]`) → `BatterySoc_AdcVolts()` → `SOC_Update()` → `OBSTransmit()` sends `chargePer`.

## Root cause: one bad reading gets latched
`SOC_Update()` discharge branch (custom_app.c:717-722):
```c
float mapped = discharge_soc(voltage_v);
new_soc = (mapped < g_soc) ? mapped : g_soc;   // can only go down
```
- When PG is HIGH (charger absent), SOC can **only go down**. Nothing raises it again until the charger is connected.
- `discharge_soc()` returns exactly **10.0** for anything below 3.6 V, and `SOC_MIN` is also 10.0. So a single conversion that reads below 3.6 V (raw ADC below about 2234) sets SOC to 10% permanently.
- There is no filtering or outlier rejection. The value is a 4-sample mean, so **one** bad sample drags the result down. For example, one sample of 0 with three good ~3.8 V samples averages to about 2.85 V, which gives 10%.
- Seeing exactly 10% (not a gradual slide) fits this: a real discharge would step down through the lerp segments.

## Likely sources of the one-off low reading (still to confirm on hardware)
1. **Load sag from the BLE radio.** OBSTask runs right after wake-up, while CPU2 may be advertising or sending. If the cell is around 3.65–3.75 V, a brief sag under radio current can push one reading below 3.6 V.
2. **Poll loops ignore errors** (custom_app.c:254, 260, 274, 279, 295, 300). `HAL_ADC_PollForConversion` returns `HAL_OK`, `HAL_ERROR` or `HAL_TIMEOUT`, never `HAL_BUSY`. So `while(...== HAL_BUSY)` exits on any result, and `HAL_ADC_GetValue` can return a stale or garbage DR value with no error flagged.
3. **ADC state after STOP2 wake-up.** LPM is enabled (`PWR_EnterStopMode` → STOP2). The ADC is left enabled from `main.c:151`, and calibration runs only once at boot. The 10 ms delay may not always be enough for the ADC and reference to settle after wake-up, which would explain an occasional bad first sample.
4. **Battery divider source impedance.** After switching from ch3 to ch4, only one conversion is thrown away. With a high-impedance divider, the first averaged samples can still be settling.

## Secondary issue (does not cause the 10% drop)
- `SOC_Init()` treats `pg && !stat` as "charge complete", but `SOC_Update()` treats PG HIGH as "charger absent" and `!pg && stat` as "charge complete". The PG/STAT meanings disagree between the two functions. Also, `Custom_APP_Init` calls `SOC_Init` twice (lines 601 and 603), which is redundant.

## How to confirm
- Set a debugger breakpoint, or add a temporary BLE characteristic or trace, that fires when `discharge_soc(voltage_v) <= 10.0f` and the previous `g_soc` was above 30. Record:
  - `OBSADCValues[2]` and each of the 4 individual samples
  - the return codes from `HAL_ADC_PollForConversion`
  - `powerGood` and `EOCStat`
- Probe VBAT on a scope at the same time: a real sag (radio) vs. a flat VBAT (ADC artefact) separates causes 1 and 3.

## Proposed fixes (when you approve changes)
1. **Make the ratchet robust** in `SOC_Update()`, discharge branch:
   - Only accept a lower SOC after N consecutive low readings (e.g. 3).
   - Or limit how fast it can fall per tick (e.g. at most 1–2% per 8 s tick).
   - Or low-pass filter `voltage_v` (EMA) before `discharge_soc()`.
2. **Reject bad samples** in `OBSADCTask()`:
   - Check `HAL_ADC_PollForConversion() == HAL_OK` and drop or retry failed conversions.
   - Use a median or trimmed mean instead of the plain mean.
   - Throw away 2–3 conversions after switching channels.
3. Optionally recalibrate or re-enable the ADC after wake-up, or delay the battery read until the radio is idle.
4. Align the PG/STAT meanings in `SOC_Init()` with `SOC_Update()`, and remove the duplicate `SOC_Init` call.

Files: `STM32_WPAN/App/custom_app.c` (`SOC_Update`, `OBSADCTask`, `SOC_Init`, `Custom_APP_Init`).

## Verification
- Run on battery for a long session (many notifications) and confirm the % falls smoothly and never snaps to 10% while VBAT is above 3.6 V.
- Inject a fake single low sample (debugger write to `OBSADCValues[2]`) and confirm SOC no longer latches.
- Test charge, charge-complete and unplug transitions to confirm there are no regressions.
