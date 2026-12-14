# Code changes: rescale battery SOC tables (3.85 V = 10 %)

Status: **not implemented**. This file defines the changes only. No code has been changed.
Base: commit `3d7720e` (v11.07), branch `ble-conn-param-power`.
Related doc: `Claude/batteryManagment.md`, sections 5.1 and 5.3.

## Goal
**3.85 V and below = 10 %.** 3.85 V is the bottom of the SOC scale. No voltage below 3.85 V is checked in either table: the 3.6 V checks and the 3.6–3.85 V segments are **removed entirely**, not moved.

## New breakpoints
4.10 V stays the top of both tables and the switch to the constant-voltage charging phase. The SOC percentages at each breakpoint do not change.

| Voltage | Raw ADC (`V × 4096 / 6.6`) | Discharge SOC | Charging floor SOC |
|---|---|---|---|
| < 3.85 V | < 2389 | 10 % | 10 % |
| 3.85 V | 2389 | 10 % | 15 % |
| 3.90 V | 2420 | 30 % | — |
| 3.95 V | 2451 | 55 % | 40 % |
| 4.025 V | 2498 | 80 % | — |
| 4.05 V | 2514 | — | 70 % |
| 4.10 V | 2545 | 100 % | 80 % |

The "Before" code blocks below show the current v11.07 code, which still has the 3.6 V checks, so it is clear what has to be replaced. After the change, the lowest voltage either function checks is 3.85 V.

## Change 1: `charging_floor_soc()`
File: `STM32_WPAN/App/custom_app.c`, around line 752.

Before:
```c
static float charging_floor_soc(float v)
{
    if (v < 3.6f) return 10.0f;
    if (v < 3.8f) return lerp_f(v, 3.6f, 3.8f, 15.0f, 40.0f);
    if (v < 4.0f) return lerp_f(v, 3.8f, 4.0f, 40.0f, 70.0f);
    if (v < 4.1f) return lerp_f(v, 4.0f, 4.1f, 70.0f, 80.0f);
    return 80.0f;
}
```

After:
```c
static float charging_floor_soc(float v)
{
    if (v < 3.85f) return 10.0f;
    if (v < 3.95f) return lerp_f(v, 3.85f, 3.95f, 15.0f, 40.0f);
    if (v < 4.05f) return lerp_f(v, 3.95f, 4.05f, 40.0f, 70.0f);
    if (v < 4.1f)  return lerp_f(v, 4.05f, 4.1f,  70.0f, 80.0f);
    return 80.0f;
}
```

## Change 2: `discharge_soc()`
File: `STM32_WPAN/App/custom_app.c`, around line 761.

Before:
```c
static float discharge_soc(float v)
{
    if (v > 4.1f)   return 100.0f;
    if (v >= 3.95f) return lerp_f(v, 3.95f, 4.1f,  80.0f, 100.0f);
    if (v >= 3.8f)  return lerp_f(v, 3.8f,  3.95f, 55.0f,  80.0f);
    if (v >= 3.7f)  return lerp_f(v, 3.7f,  3.8f,  30.0f,  55.0f);
    if (v >= 3.6f)  return lerp_f(v, 3.6f,  3.7f,  10.0f,  30.0f);
    return 10.0f;
}
```

After:
```c
static float discharge_soc(float v)
{
    if (v > 4.1f)    return 100.0f;
    if (v >= 4.025f) return lerp_f(v, 4.025f, 4.1f,   80.0f, 100.0f);
    if (v >= 3.95f)  return lerp_f(v, 3.95f,  4.025f, 55.0f,  80.0f);
    if (v >= 3.9f)   return lerp_f(v, 3.9f,   3.95f,  30.0f,  55.0f);
    if (v >= 3.85f)  return lerp_f(v, 3.85f,  3.9f,   10.0f,  30.0f);
    return 10.0f;
}
```

## Change 3 (optional): version string
`custom_app.c:76`: `#define OBSVERSION "Wine_UV_7.2.11.07"` → `"Wine_UV_7.2.11.08"`, so the new scaling can be told apart over BLE.

## Not changed
- `SOC_MIN` (10 %), `SOC_FULL`, `SOC_MAX_CHARGING`, `SOC_INCREMENT_PCT`, `SOC_MAX_DROP_PER_TICK`.
- The 4.1 V constant-voltage threshold in `SOC_Update()`.
- `BAT_ADC_MIN` / `BAT_ADC_MAX` (3.00 V / 4.35 V). These are sanity limits on the reading, not SOC points.
- `SOC_Init()` / `SOC_Update()` logic. The PG/STAT mismatch in `SOC_Init` (batteryManagment.md §8 item 1) is a separate fix.

## Effects to expect
- 10 % is reported from 3.85 V and below, and nothing below 3.85 V is told apart. That leaves margin before the cell is really empty.
- The tables are twice as steep. One ADC step (about 1.6 mV) can move SOC by up to about 0.8 % instead of 0.4 %. The 1 %-per-update limit while discharging and the trimmed-mean ADC filter still apply.
- Charging: SOC reaches the 80 % floor at the same 4.10 V, but passes 15–70 % over a narrower voltage band.

## Verification after the change
1. Build both Debug and Release with no new warnings.
2. Desk-check the new tables at the breakpoints. Discharge: 3.84 V → 10 %, 3.875 V → 20 %, 3.925 V → 42.5 %, 3.9875 V → 67.5 %, 4.0625 V → 90 %, 4.11 V → 100 %. Charging floor: 3.90 V → 27.5 %, 4.00 V → 55 %, 4.075 V → 75 %.
3. On hardware, on a bench supply in place of the cell: step the voltage through the breakpoints and check `BATPER` over BLE. Allow for the 1 %-per-update discharge limit, and power-cycle to test each point through `SOC_Init`.
4. Charge / charge-complete / unplug cycle: no unexpected jumps.
5. Check that no `3.6f` (or any threshold below `3.85f`) is left in `charging_floor_soc()` or `discharge_soc()`.
6. Remove the "pending code change" notes from `batteryManagment.md` and its plan copy (header note and §8 item 7).
