# Film Processor Controller Architecture

## Current implementation (2026-12-09)

- The actual MCU carrier has two 11-pin headers; retain the current J1/J2 pinout.
- J1-6 / PD2 / TIM1_CH1 connects to DRV8871 U2-3 / IN1.
- J1-8 / PD4 connects to DRV8871 U2-2 / IN2; PD3 is unused by the motor.
- Forward uses IN1=PWM, IN2=0. Reverse uses IN1=inverted PWM,
  IN2=1 (drive/brake modulation), so requested speed increases drive duty
  in both directions. Zero speed coasts; brake drives both inputs high.
- PWM is 1 kHz at the current 48 MHz timer clock. 100% uses CCR=ARR+1.
- Direction changes include a 20 ms coast interval, not a guarantee of
  mechanical standstill. Startup ramp and stall detection are not implemented.
- MANUAL JOG and EDIT SPEED share `motor_direction`; double-click changes it.
  All direction icons and timed start/resume use this same state. In EDIT SPEED,
  click saves after the double-click window; hold restores both speed and
  direction. Direction is session-only and defaults to forward at power-on.
- V1.1 adds AUTO REV between SPEED and BACK. Its submenu toggles enable,
  edits a 5–300 second interval in 5 second steps, or returns. Defaults: OFF,
  30 seconds. These two settings persist alongside time and speed; version-1
  Flash records retain their time/speed and receive the new defaults.
- Automatic reversal runs only in PROCESS_RUNNING: drive for the interval,
  coast for 300 ms, toggle the shared direction and restart. The coast uses
  wall time, so scheduler catch-up cannot shorten it. Pause freezes both
  interval and remaining coast; stop/restart clears them. Completion takes
  precedence over reversal. Total countdown includes the coast. Manual jog
  retains its explicit double-click direction change and existing 20 ms coast.
- HOME/RUNNING/PAUSED show `A` when auto reverse is enabled; automatic coast
  shows `WAIT`. All direction arrows reflect the shared current direction.
- The schematic uses a bare DRV8871, powered from 12 V at VM. It has no
  separate 3.3 V supply pin. The module VIN assumptions below are historical
  and must not be applied without that module's own schematic.
- Logic supply is KP521403LGA fixed 3.3 V. Buzzer circuitry is unchanged.
- PCB has been synchronized with the added power and motor circuits.
- 2026-12-09: the three keys were replaced by one external EC11 encoder on J7.
  A=PD0, B=PC3, push switch=PC4, C/E=GND, with 4.7k pull-ups to 3.3 V.
  All three inputs are active low.
- Encoder A/B are captured by EXTI0/EXTI3 on both edges (`EXTI7_0_IRQn`);
  the ISR decodes the quadrature table and queues detents, so OLED refresh
  latency cannot drop counts. The push switch is polled once per 1 ms
  tick by `keys_poll_1ms()`. The fitted encoder is configured for two
  quadrature transitions per detent (half-step), based on the 2026-12-15
  bench report that the previous four-transition setting needed two clicks
  per event. Confirm one event per click after flashing;
  if the direction is reversed on the bench, set
  `ENCODER_DIRECTION_INVERTED` to 1 in `src/keys.c`.
- TIM2 provides a strict 1 kHz interrupt timebase (`src/timebase.c`).
  The main loop advances the key state machine and `app_tick_10ms()` from
  elapsed ticks, so an OLED refresh cannot slow down the process timer.
- Key events are now `KEY_EVENT_ROTATE_CW`, `KEY_EVENT_ROTATE_CCW`,
  `KEY_EVENT_CLICK`, `KEY_EVENT_DOUBLE_CLICK`, and `KEY_EVENT_LONG_PRESS`.
- UI mapping: HOME click=run, hold=settings, double-click=manual jog;
  SETTINGS turn=cursor, click=enter, hold=home; EDIT pages turn=+-5,
  click=save, hold=cancel (restore the value from page entry);
  RUNNING/PAUSED click=pause/resume, hold=stop; MANUAL JOG turn=speed,
  click=run/stop, double-click=direction, hold=exit.

The implementation details above supersede conflicting prototype plans below.

## 1. Project Goal

Use `CH32V003F4P6/F4U6` as the main controller for a film processing machine.

Current confirmed conditions:

- Use the existing `20-pin` minimum development board.
- Use internal `HSI` clock source first, without external crystal.
- Need one motor control PWM output.
- Need three user buttons.
- Need one mini OLED display.
- Development stage must keep `SWIO` and `NRST` available.

This document is the baseline architecture for the hardware and firmware in the `filmprocesser` project.

## 2. Design Principles

- Prioritize stable bring-up over extreme pin utilization.
- Reserve debug capability during the full prototype stage.
- Keep display interface simple and low pin-count.
- Keep motor drive interface generic so the same MCU board can connect to different external driver boards later.
- Avoid using optional remap unless pin pressure forces it.

## 3. MCU Resource Summary

For this project, the important `CH32V003` resources are:

- `TIM1`: advanced timer, suitable for stable PWM generation.
- `TIM2`: general-purpose timer, reserved for future speed measurement, periodic scheduler, or buzzer if needed.
- `I2C1`: suitable for OLED, lowest pin cost.
- `USART1`: reserved for debug log and factory test if needed.
- `EXTI0..EXTI7`: enough for three buttons, but button pins must use different EXTI line numbers.
- `GPIO`: 20-pin package is enough for this machine if debug pins are preserved.

## 4. Recommended Hardware Allocation

### 4.1 Fixed Reserved Pins

These pins should not be consumed by normal application logic during development:

- `PD1`: `SWIO`
- `PD7`: `NRST`

Recommended board-level treatment:

- Add a debug/programming header exposing `VCC`, `GND`, `SWIO`, `NRST`.
- Keep `NRST` with a standard reset RC network.

### 4.2 Core I/O Assignment

Recommended first-version pin plan:

| Function | Pin | Notes |
| --- | --- | --- |
| Motor IN1 / PWM | `PD2` | `TIM1_CH1`, primary PWM/control output |
| Motor IN2 / DIR | `PD4` | General GPIO output |
| Buzzer | `PD5` | Active buzzer GPIO output |
| Button 1 | `PD0` | Use `EXTI0`, active low |
| Button 2 | `PC3` | Use `EXTI3`, active low |
| Button 3 | `PC4` | Use `EXTI4`, active low |
| OLED SDA | `PC1` | `I2C1_SDA` |
| OLED SCL | `PC2` | `I2C1_SCL` |
| Debug | `PD1` | `SWIO` |
| Reset | `PD7` | `NRST` |

### 4.3 Reserved for Future Expansion

The following pins should stay as flexible GPIO in the first hardware revision if possible:

- `PC0`
- `PC5`
- `PC6`
- `PC7`
- `PD3`
- `PD6`
- `PA1`
- `PA2`

Potential future uses:

- Tank level sensor
- Temperature sensor input
- Hall/encoder input
- Status LED
- External UART module

## 5. Interface Strategy

### 5.1 OLED Interface

Use `I2C OLED` as the default plan.

Reason:

- Only uses two pins.
- Common small OLED modules are easy to source.
- Refresh rate is adequate for menu, status, timer, and process state display.

Recommended display class:

- `SSD1306` or `SH1106`
- `128x64`
- `3.3V` logic preferred

### 5.2 Motor Drive Interface

The MCU should not drive the motor directly.

### 5.2.1 Motor Selection Decision

Motor type is now fixed for the first prototype:

- model family: `20GA-130`
- nominal voltage: `12V`
- reduction ratio: `73:1`
- motor type: `brushed DC metal gearmotor`
- target rated speed: about `100 rpm`
- output shaft: `D4 x 11 mm`
- no encoder in the first revision

Recommended size class:

- selected: `20D` class metal gearmotor
- fallback for heavier mechanics: `25D/37D` metal gearmotor

Baseline first-choice specification:

- nominal voltage: `12V`
- gearbox: `all-metal`
- reduction ratio: `73:1`
- target rated speed: about `100 rpm`
- shaft: `4 mm D-shaft`
- practical working current target: design with margin for `0.5 A` to `1.0 A` running current
- startup / stall design target: leave driver and supply margin for `>= 2 A` transient current

This choice is based on the current machine assumptions:

- the mechanism needs continuous rotation rather than precise indexed positioning
- speed control is needed, but absolute angular position is not
- the controller already reserves `PWM + DIR + EN`, which matches a brushed motor driver well
- a brushed gearmotor is simpler, quieter to integrate, and lower risk than a stepper solution for the first prototype

This choice matches the current mechanical assumptions:

- dev tank load is generally within `1.5 kg`
- the mechanism needs continuous low-speed motion
- software PWM speed control will be used
- absolute shaft angle control is not required

Motor types rejected for the first prototype:

- `28BYJ-48` and similar small geared steppers
  - too much backlash risk
  - lower mechanical robustness
  - less suitable for wet-process machine mechanics
  - would force a different control and power architecture

Recommended external driver interface:

- `IN1`: PWM or logic input
- `IN2`: direction or complementary logic input
- `VM`: motor power input
- `GND`: common reference
- `OUT1/OUT2`: motor terminals

This keeps the controller compatible with:

- brushed DC motor driver boards
- step/dir style motor modules if later adapted through logic conversion
- custom MOSFET driver stages

If the final machine uses a pump or gearmotor that only needs on/off speed selection, one control line can later be simplified in firmware.

### 5.2.2 Motor Driver Decision

Because the motor is fixed at `12V brushed DC`, the driver options are narrowed to protected single-motor H-bridge devices or ready-made modules.

Recommended priority:

1. `DRV8871`
2. `DRV8876`
3. `TB6612FNG`
4. `VNH5019` or `BTN8982` class only if the mechanism later proves much heavier than expected

Driver notes:

- `DRV8871`
  - single brushed-DC H-bridge
  - `6.5V` to `45V` motor supply
  - `3.6A` peak current
  - simple `PWM / direction` style control
  - good first choice for one motor, one MCU, one compact board
  - selected module for the first prototype

- `DRV8876`
  - single brushed-DC H-bridge
  - `4.5V` to `37V` motor supply
  - `3.5A` peak current
  - integrated current sensing and current regulation
  - stronger diagnostic margin than simpler drivers

- `TB6612FNG`
  - classic dual brushed motor driver
  - up to `15V` motor supply
  - `1.2A` average, `3.2A` peak
  - still usable, but design margin is lower for motor startup or jam conditions

- `VNH5019` / `BTN8982`
  - much stronger and physically larger solutions
  - more suitable if later testing shows repeated high current peaks, hard reversals, or stronger mechanics

Not recommended:

- `DRV8833`
  - motor supply upper limit is `10.8V`
  - not appropriate for a `12V` motor rail

### 5.2.3 Selected DRV8871 Module

The selected first-prototype driver is a ready-made `DRV8871` module.

Observed module interface:

- power side
  - `VM+`
  - `VM-`
- motor side
  - `OUT1`
  - `OUT2`
- logic side
  - `GND`
  - `VIN`
  - `IN1`
  - `IN2`

Module characteristics from the vendor page/image:

- operating voltage: `6.5V to 45V`
- logic control: `3.3V / 5V`
- peak output current: up to `3.6A`
- default current limit on module: about `2A`
- protection: `UVLO`, `OCP`, `TSD`

Important interpretation:

- `VIN` on this module is logic-side supply, not motor supply
- `VM+ / VM-` are the motor power input terminals
- MCU `GND` and module `GND` must be connected together

### 5.2.4 DRV8871 Wiring Plan

Recommended wiring to `CH32V003`:

| DRV8871 module pin | MCU / power connection | Notes |
| --- | --- | --- |
| `VM+` | external `12V` motor supply positive | motor power rail |
| `VM-` | power ground | motor power return |
| `OUT1` | motor terminal A | swap with OUT2 if direction is reversed |
| `OUT2` | motor terminal B | swap with OUT1 if direction is reversed |
| `GND` | MCU ground | must share common ground with MCU |
| `VIN` | MCU `3.3V` | logic supply |
| `IN1` | `PD2` | use PWM here |
| `IN2` | `PD4` | use direction/static logic here |

Recommended role for `PD5`:

- drive an active buzzer in the first version
- keep default output low at boot

### 5.2.8 Buzzer Reminder

The first version includes a countdown reminder buzzer.

Selected pin:

- `PD5`

Recommended hardware type:

- `active buzzer`
- single GPIO on/off control

Reminder behavior:

- trigger once when process remaining time first reaches `30 seconds`
- keep buzzer on for `3 seconds`
- then turn buzzer off automatically

Implementation note:

- use simple GPIO level control only
- do not generate audio PWM in the first version
- if a passive buzzer is used, the implementation must be changed later

### 5.2.5 DRV8871 Control Convention

For firmware, use this fixed convention:

- forward drive:
  - `IN1 = PWM`
  - `IN2 = 0`
- reverse drive:
  - `IN1 = 0`
  - `IN2 = PWM`
- coast / sleep:
  - `IN1 = 0`
  - `IN2 = 0`
- brake:
  - `IN1 = 1`
  - `IN2 = 1`

For the first prototype:

- only use one physical motion direction unless mechanics require reverse
- use `coast` as the normal stop mode
- reserve `brake` for emergency stop or later tuning

This reduces startup complexity and mechanical shock.

### 5.2.6 Power and Layout Notes

For safe first-prototype wiring:

- motor supply should be an external stable `12V` source
- add a bulk capacitor close to the DRV8871 module power input, recommended starting point:
  - `220uF to 470uF` electrolytic
  - plus `0.1uF` ceramic
- MCU `3.3V` regulator should not power the motor
- route motor power and logic ground in a controlled way and join them at a solid common ground point
- keep motor wires away from `SWIO`, `I2C`, and button traces where possible

### 5.2.7 Practical Risk Notes

Even with a DRV8871 module, avoid these conditions:

- repeated hard reversal at high duty cycle
- long-duration stall
- immediate 100 percent duty startup under heavy load

Recommended first firmware limits:

- startup PWM ramp instead of full-step jump
- default duty cap during bring-up, for example `<= 60%`
- brief stop delay before reverse direction

### 5.3 Button Interface

Three buttons should use:

- pull-up input
- press to GND
- software debounce

Suggested semantic assignment:

- `Button 1`: Up / Increase
- `Button 2`: Down / Decrease
- `Button 3`: OK / Start / Menu

This is enough for a simple hierarchical UI without a rotary encoder.

## 6. Clock Strategy

Use internal `HSI` first.

Reasons:

- Existing development board already uses `HSI`.
- Frees `PA1` and `PA2` from crystal dependency.
- Simplifies prototype hardware.
- Timing precision is sufficient for PWM control, UI, and process timers in the early stage.

When to reconsider external clock:

- If total process timing needs tighter long-duration absolute accuracy.
- If serial communication margin becomes tight in a noisy environment.
- If a later closed-loop speed regulation scheme depends on more accurate timing.

At the current stage, external crystal is not necessary.

## 7. System Functional Architecture

### 7.1 Application Blocks

Recommended firmware split:

- `board`
  - clock init
  - GPIO init
  - basic pin control
- `motor`
  - PWM init
  - duty control
  - direction and enable control
- `keys`
  - EXTI capture
  - debounce
  - short/long press event generation
- `display`
  - I2C driver
  - OLED driver
  - page rendering
- `ui`
  - menu state machine
  - parameter editing
- `process`
  - film processing workflow state machine
  - timing and inter-step transitions
- `storage`
  - optional parameter persistence in flash
- `safety`
  - fault state
  - startup checks
  - watchdog feed

### 7.2 State Machine Recommendation

The machine should be built around explicit system states rather than blocking delay-heavy logic.

Recommended top-level states:

- `BOOT`
- `IDLE`
- `MENU`
- `READY`
- `RUNNING`
- `PAUSED`
- `DONE`
- `ERROR`

This structure is important because film processing logic is sequence-driven and will later need:

- time-based transitions
- pause/resume
- user cancellation
- fault handling

## 8. Timing Strategy

Recommended timer usage:

- `TIM1`: motor PWM output
- `SysTick` or periodic `TIM2`: system tick, for example `1ms`

Use the periodic tick for:

- button debounce
- UI timing
- process countdown
- timeout management

Avoid building the system around long `Delay_Ms()` calls in application logic.

## 9. Safety and Reliability Considerations

Even in the first prototype, reserve these design hooks:

- external motor driver with proper flyback/current handling
- power input decoupling near MCU
- display and logic power matched to voltage domain
- watchdog support in firmware
- fail-safe output state on startup

Recommended startup default:

- motor disabled
- PWM duty = 0
- screen initialized after outputs are safe
- user must explicitly start the process

## 10. Suggested Firmware Roadmap

### Phase 1: Bring-up

- Confirm clock and debug environment
- Blink LED or toggle one spare pin
- Bring up UART log if needed
- Bring up OLED over I2C
- Bring up three buttons
- Bring up one PWM output on `PD2`

### Phase 2: Basic Control

- Add motor enable and direction control
- Add on-screen manual speed control
- Add key event abstraction
- Add non-blocking system tick scheduling

### Phase 3: UI and Workflow

- Build menu pages
- Add process parameter editing
- Add simple workflow execution state machine
- Add pause, cancel, and completion handling

### Phase 4: Robustness

- Add watchdog
- Add flash parameter storage
- Add error handling and fault display
- Add optional sensor inputs

## 11. UI Page Layout

Display baseline:

- controller: `SSD1306`
- size: `0.96 inch`
- resolution: `128x64`
- language: `English`
- input keys: `A`, `B`, `C`

Design rules:

- text-only UI
- no voltage shown on home page
- no recipe system in first version
- no recipe settings item
- `A+B+C` together enters hidden `MANUAL JOG`
- `ERROR` page is designed now but not wired into the current project flow

### 11.1 BOOT

Shown at startup, then automatically transitions to `HOME`.

```text
+----------------------+
|                      |
|    FILM PROCESSOR    |
|                      |
|      CH32V003        |
|                      |
|       BOOTING        |
|                      |
+----------------------+
```

### 11.2 HOME

Main idle page.

- single press `A`: enter `SETTINGS`
- single press `B`: start process and enter `RUNNING`

```text
+----------------------+
| HOME                 |
|                      |
| Target Time 03:30    |
| Speed       72%      |
|                      |
| System Ready         |
| A:Set   B:Run        |
+----------------------+
```

### 11.3 SETTINGS

Settings list page.

- `A/C`: move selection
- `>` marks current item
- `B`: enter selected item

Items:

- `Time`
- `Speed`
- `Done`

```text
+----------------------+
| SETTINGS             |
| > Time     03:30     |
|   Speed    72%       |
|   Done               |
|                      |
| A/C:Move  B:Enter    |
|                      |
+----------------------+
```

Behavior:

- select `Time`, then press `B` -> `EDIT TIME`
- select `Speed`, then press `B` -> `EDIT SPEED`
- select `Done`, then press `B` -> `HOME`

### 11.4 EDIT TIME

Only one target time is used in the first version.

- `A`: decrease
- `C`: increase
- `B`: save and return to `SETTINGS`
- single click on `A/C`: adjust by `1 second`
- double click on `A/C`: adjust by `10 seconds`

```text
+----------------------+
| EDIT TIME            |
|                      |
|       03:30          |
|                      |
|    Target Time       |
|                      |
| A:-     B:Save   C:+ |
+----------------------+
```

Time-edit interaction rule:

- `A` single click: `-1s`
- `A` double click: `-10s`
- `C` single click: `+1s`
- `C` double click: `+10s`
- `B`: save current target time and return to `SETTINGS`

Implementation note:

- button handling must distinguish at least:
  - single click
  - double click
  - long press
- for the first version, double-click recognition is required only for `EDIT TIME`

### 11.5 EDIT SPEED

- `A`: decrease
- `C`: increase
- `B`: save and return to `SETTINGS`

```text
+----------------------+
| EDIT SPEED           |
|                      |
|        72%           |
|                      |
|      0 - 100%        |
|                      |
| A:-     B:Save   C:+ |
+----------------------+
```

### 11.6 RUNNING

Process running page.

- `A`: hold to stop
- `B`: pause and enter `PAUSED`

```text
+----------------------+
| RUNNING              |
|                      |
|       02:18          |
|                      |
|  Speed 72%           |
|  HOLD A to stop      |
| A:Stop   B:Pause     |
+----------------------+
```

Notes:

- `A:Stop` means long-press behavior
- the displayed remaining time should update live during execution

### 11.7 PAUSED

Pause page entered from `RUNNING`.

- `A`: hold to stop
- `B`: resume and return to `RUNNING`

```text
+----------------------+
| PAUSED               |
|                      |
|       02:18          |
|                      |
|  HOLD A to stop      |
|                      |
| A:Stop    B:Resume   |
+----------------------+
```

### 11.8 COMPLETE

Process finished page.

- `B`: acknowledge and return to `HOME`

```text
+----------------------+
| COMPLETE             |
|                      |
|   Process Finished   |
|                      |
|    Total  03:30      |
|                      |
|        B:OK          |
+----------------------+
```

### 11.9 MANUAL JOG

Hidden debug/service page.

Entry:

- press `A+B+C` together

```text
+----------------------+
| MANUAL JOG           |
|                      |
| Speed : 35%          |
| Dir   : FWD          |
| Motor : OFF          |
| B dbl:Dir hold:Exit |
| A:-  B:Run   C:+     |
+----------------------+
```

This page is intended for:

- motor debug
- mechanism bring-up
- manual motion checks

Current first-version behavior:

- `A single`: decrease jog speed
- `B single`: toggle jog motor run/stop
- `B double`: toggle jog direction
- `B hold`: exit to `HOME`
- `C single`: increase jog speed
- `A+B+C combo`: also exits the hidden page

### 11.10 ERROR

Reserved page design only.

Do not wire this page into the current first-version project flow yet.

```text
+----------------------+
| ERROR                |
|                      |
|     MOTOR STALL      |
|                      |
|   Check mechanism    |
|                      |
|        B:OK          |
+----------------------+
```

### 11.11 UI Flow Summary

```text
BOOT
  -> HOME

HOME
  A -> SETTINGS
  B -> RUNNING
  A+B+C -> MANUAL JOG

SETTINGS
  A/C -> move selection
  B on Time  -> EDIT TIME
  B on Speed -> EDIT SPEED
  B on Done  -> HOME

EDIT TIME
  A/C adjust
  B save -> SETTINGS

EDIT SPEED
  A/C adjust
  B save -> SETTINGS

RUNNING
  hold A -> HOME
  B -> PAUSED
  timer done -> COMPLETE

PAUSED
  hold A -> HOME
  B -> RUNNING

COMPLETE
  B -> HOME
```

### 11.12 Key Event Table

Key naming:

- `A`
- `B`
- `C`

Event naming:

- `single`: short press and release
- `double`: two short presses within the double-click window
- `hold`: long press
- `combo`: simultaneous multi-key press

General implementation guidance:

- long press should override short-press action if the press duration crosses the hold threshold
- double click is required only where explicitly defined
- if an event is not listed for a page, treat it as `no action`

Recommended baseline timing:

- debounce: about `20ms` to `40ms`
- double-click window: about `250ms` to `350ms`
- hold threshold: about `700ms` to `1000ms`

#### BOOT

| Key/Event | Action |
| --- | --- |
| `A single` | no action |
| `A double` | no action |
| `A hold` | no action |
| `B single` | no action |
| `B double` | no action |
| `B hold` | no action |
| `C single` | no action |
| `C double` | no action |
| `C hold` | no action |
| `A+B+C combo` | no action |

#### HOME

| Key/Event | Action |
| --- | --- |
| `A single` | enter `SETTINGS` |
| `A double` | no action |
| `A hold` | no action |
| `B single` | start process, enter `RUNNING` |
| `B double` | no action |
| `B hold` | no action |
| `C single` | no action |
| `C double` | no action |
| `C hold` | no action |
| `A+B+C combo` | enter `MANUAL JOG` |

#### SETTINGS

| Key/Event | Action |
| --- | --- |
| `A single` | move selection up / previous item |
| `A double` | no action |
| `A hold` | optional fast-scroll, first version may keep no action |
| `B single` | enter selected item |
| `B double` | no action |
| `B hold` | no action |
| `C single` | move selection down / next item |
| `C double` | no action |
| `C hold` | optional fast-scroll, first version may keep no action |
| `A+B+C combo` | no action |

#### EDIT TIME

| Key/Event | Action |
| --- | --- |
| `A single` | `-1 second` |
| `A double` | `-10 seconds` |
| `A hold` | optional continuous decrement, first version may keep no action |
| `B single` | save and return to `SETTINGS` |
| `B double` | no action |
| `B hold` | no action |
| `C single` | `+1 second` |
| `C double` | `+10 seconds` |
| `C hold` | optional continuous increment, first version may keep no action |
| `A+B+C combo` | no action |

#### EDIT SPEED

| Key/Event | Action |
| --- | --- |
| `A single` | decrement speed by one step |
| `A double` | no action |
| `A hold` | optional continuous decrement, first version may keep no action |
| `B single` | save and return to `SETTINGS` |
| `B double` | no action |
| `B hold` | no action |
| `C single` | increment speed by one step |
| `C double` | no action |
| `C hold` | optional continuous increment, first version may keep no action |
| `A+B+C combo` | no action |

Speed-step note:

- first version can use `1%` per step
- if adjustment feels too slow in practice, this may be changed later without changing page layout

#### RUNNING

| Key/Event | Action |
| --- | --- |
| `A single` | no action |
| `A double` | no action |
| `A hold` | stop process and return to `HOME` |
| `B single` | pause process and enter `PAUSED` |
| `B double` | no action |
| `B hold` | no action |
| `C single` | no action |
| `C double` | no action |
| `C hold` | no action |
| `A+B+C combo` | no action |

#### PAUSED

| Key/Event | Action |
| --- | --- |
| `A single` | no action |
| `A double` | no action |
| `A hold` | stop process and return to `HOME` |
| `B single` | resume process and return to `RUNNING` |
| `B double` | no action |
| `B hold` | no action |
| `C single` | no action |
| `C double` | no action |
| `C hold` | no action |
| `A+B+C combo` | no action |

#### COMPLETE

| Key/Event | Action |
| --- | --- |
| `A single` | no action |
| `A double` | no action |
| `A hold` | no action |
| `B single` | acknowledge and return to `HOME` |
| `B double` | no action |
| `B hold` | no action |
| `C single` | no action |
| `C double` | no action |
| `C hold` | no action |
| `A+B+C combo` | no action |

#### MANUAL JOG

| Key/Event | Action |
| --- | --- |
| `A single` | decrease jog speed |
| `A double` | no action |
| `A hold` | optional continuous decrease, first version may keep no action |
| `B single` | toggle jog run/stop |
| `B double` | toggle jog direction |
| `B hold` | exit to `HOME` |
| `C single` | increase jog speed |
| `C double` | no action |
| `C hold` | optional continuous increase, first version may keep no action |
| `A+B+C combo` | exit hidden page |

#### ERROR

| Key/Event | Action |
| --- | --- |
| `A single` | no action |
| `A double` | no action |
| `A hold` | no action |
| `B single` | acknowledge error |
| `B double` | no action |
| `B hold` | no action |
| `C single` | no action |
| `C double` | no action |
| `C hold` | no action |
| `A+B+C combo` | no action |

First-version implementation priority:

- required:
  - `A single`
  - `B single`
  - `C single`
  - `A hold` in `RUNNING`
  - `A hold` in `PAUSED`
  - `A/C double` in `EDIT TIME`
  - `A+B+C combo` in `HOME`
- optional for later:
  - hold-repeat acceleration in edit pages
  - fast scroll in settings
  - extra manual-jog shortcuts

### 11.13 Parameter Persistence

The first version includes parameter persistence across power cycles.

Persisted parameters:

- `target_time_sec`
- `speed_percent`

Storage medium:

- internal MCU `Flash`

Storage strategy:

- reserve the last `64-byte` Flash page for settings only
- settings page address: `0x08003FC0`
- application code space is reduced accordingly so program code does not overwrite settings

Stored record fields:

- `magic`
- `version`
- `target_time_sec`
- `speed_percent`
- `checksum`

Boot behavior:

- on startup, firmware reads settings from the reserved Flash page
- if the record is valid, values are restored
- if the record is invalid or empty, firmware falls back to defaults

Defaults:

- `Target Time = 03:30`
- `Speed = 72%`

Save behavior:

- pressing `B:Save` in `EDIT TIME` writes settings to Flash
- pressing `B:Save` in `EDIT SPEED` writes settings to Flash

Implementation note:

- this is direct Flash storage, not external EEPROM
- settings are not written on every key change
- settings are written only on explicit save action to reduce erase/write wear

## 12. Open Design Questions

These points still need confirmation before schematic freeze:

- Final motor type: brushed DC, stepper, pump, or gearmotor
- Whether motor feedback is required
- OLED actual module type and voltage
- Whether temperature sensing is required
- Whether liquid level or door-cover safety switch is required
- Whether a buzzer or status LED is mandatory

These choices may change the priority of the reserved pins, but the current plan leaves enough margin for a first revision.

## 13. Software State Machine And Event Design

This section converts the agreed UI and control behavior into a software-oriented model that can be directly implemented in the `filmprocesser` firmware.

Design goals:

- explicit state machine, not delay-driven page jumps
- one source of truth for UI page state
- one source of truth for process execution state
- clear separation between raw key scan, key event decoding, and application action handling

### 13.1 Recommended Software Layers

Suggested module split:

- `key_scan`
  - GPIO sampling
  - debounce
  - press/release timing
- `key_event`
  - single click detection
  - double click detection
  - hold detection
  - combo detection
- `ui_state`
  - active page tracking
  - cursor/index tracking
  - page-local temporary edit values
- `process_state`
  - idle / running / paused / complete
  - countdown timing
  - motor command policy
- `app_controller`
  - routes key events to page handlers
  - updates process and UI state
- `display_render`
  - converts current UI model into SSD1306 drawing commands

This separation is important because:

- key timing logic should not be mixed with page logic
- page drawing should not contain process rules
- process timing should continue to be correct even if page layout changes later

### 13.2 Top-Level State Groups

The firmware should use at least two major state groups:

- `SystemPage`
- `ProcessState`

These are related, but they are not the same thing.

Example:

- page may be `PAUSED`
- process state may also be `PAUSED`

But:

- page `SETTINGS` does not mean process state changed
- page `MANUAL_JOG` is not a normal process state

### 13.3 Page Enumeration

Recommended page enum:

```c
typedef enum
{
    PAGE_BOOT = 0,
    PAGE_HOME,
    PAGE_SETTINGS,
    PAGE_EDIT_TIME,
    PAGE_EDIT_SPEED,
    PAGE_RUNNING,
    PAGE_PAUSED,
    PAGE_COMPLETE,
    PAGE_MANUAL_JOG,
    PAGE_ERROR,
} SystemPage;
```

Meaning:

- `PAGE_BOOT`
  - power-up splash page
- `PAGE_HOME`
  - idle main page
- `PAGE_SETTINGS`
  - settings list
- `PAGE_EDIT_TIME`
  - target time edit page
- `PAGE_EDIT_SPEED`
  - speed edit page
- `PAGE_RUNNING`
  - active process page
- `PAGE_PAUSED`
  - paused process page
- `PAGE_COMPLETE`
  - completion page
- `PAGE_MANUAL_JOG`
  - hidden service/debug page
- `PAGE_ERROR`
  - reserved fault page

### 13.4 Process State Enumeration

Recommended process state enum:

```c
typedef enum
{
    PROCESS_IDLE = 0,
    PROCESS_RUNNING,
    PROCESS_PAUSED,
    PROCESS_COMPLETE,
    PROCESS_ERROR,
    PROCESS_MANUAL_JOG,
} ProcessState;
```

Meaning:

- `PROCESS_IDLE`
  - default non-running state
- `PROCESS_RUNNING`
  - countdown active, motor enabled
- `PROCESS_PAUSED`
  - countdown frozen, motor disabled
- `PROCESS_COMPLETE`
  - process finished normally
- `PROCESS_ERROR`
  - reserved for later fault flow
- `PROCESS_MANUAL_JOG`
  - service/debug movement mode

### 13.5 Settings Item Enumeration

Recommended settings list enum:

```c
typedef enum
{
    SETTING_ITEM_TIME = 0,
    SETTING_ITEM_SPEED,
    SETTING_ITEM_DONE,
    SETTING_ITEM_COUNT,
} SettingItem;
```

This keeps the settings cursor handling simple and bounded.

### 13.6 Key Enumeration

Recommended key enum:

```c
typedef enum
{
    KEY_A = 0,
    KEY_B,
    KEY_C,
    KEY_COUNT,
} KeyId;
```

### 13.7 Key Event Enumeration

Recommended key event enum:

```c
typedef enum
{
    KEY_EVENT_NONE = 0,

    KEY_EVENT_A_SINGLE,
    KEY_EVENT_A_DOUBLE,
    KEY_EVENT_A_HOLD,

    KEY_EVENT_B_SINGLE,
    KEY_EVENT_B_DOUBLE,
    KEY_EVENT_B_HOLD,

    KEY_EVENT_C_SINGLE,
    KEY_EVENT_C_DOUBLE,
    KEY_EVENT_C_HOLD,

    KEY_EVENT_ABC_COMBO,
} KeyEvent;
```

This is intentionally explicit.

Reason:

- CH32V003 resources are small
- explicit enums are easier to debug than generic structs in early firmware
- page handlers become straightforward `switch` logic

### 13.8 Event Support Policy

Not every page needs every event.

First-version required support:

- `KEY_EVENT_A_SINGLE`
- `KEY_EVENT_B_SINGLE`
- `KEY_EVENT_C_SINGLE`
- `KEY_EVENT_A_HOLD`
- `KEY_EVENT_A_DOUBLE`
- `KEY_EVENT_C_DOUBLE`
- `KEY_EVENT_ABC_COMBO`

First-version optional support:

- `KEY_EVENT_B_DOUBLE`
- `KEY_EVENT_B_HOLD`
- `KEY_EVENT_C_HOLD`

Recommended implementation rule:

- event generator may decode more events than needed
- page handlers should ignore unsupported events explicitly

### 13.9 Application Data Model

Recommended main application state structure:

```c
typedef struct
{
    SystemPage page;
    ProcessState process;

    SettingItem settings_cursor;

    uint16_t target_time_sec;
    uint16_t remaining_time_sec;
    uint8_t speed_percent;

    uint8_t motor_running;
    uint8_t motor_direction;

    uint8_t jog_speed_percent;
    uint8_t jog_motor_running;
    uint8_t jog_direction;

    uint8_t error_code;
} AppState;
```

Notes:

- `target_time_sec`
  - the configured run time
- `remaining_time_sec`
  - decremented only while process runs
- `speed_percent`
  - normal process speed
- `motor_running`
  - current commanded motor state
- `jog_*`
  - separate from normal process settings to avoid accidental coupling
- `error_code`
  - reserved for future use

### 13.10 Default Initial Values

Recommended first boot defaults:

```c
page = PAGE_BOOT;
process = PROCESS_IDLE;
settings_cursor = SETTING_ITEM_TIME;

target_time_sec = 210;      // 03:30
remaining_time_sec = 210;
speed_percent = 72;

motor_running = 0;
motor_direction = 0;        // 0 = FWD, 1 = REV

jog_speed_percent = 35;
jog_motor_running = 0;
jog_direction = 0;

error_code = 0;
```

### 13.11 Page Transition Rules

Recommended page transition table:

| From | Event / Condition | To |
| --- | --- | --- |
| `PAGE_BOOT` | boot timeout complete | `PAGE_HOME` |
| `PAGE_HOME` | `KEY_EVENT_A_SINGLE` | `PAGE_SETTINGS` |
| `PAGE_HOME` | `KEY_EVENT_B_SINGLE` | `PAGE_RUNNING` |
| `PAGE_HOME` | `KEY_EVENT_ABC_COMBO` | `PAGE_MANUAL_JOG` |
| `PAGE_SETTINGS` | `B` on `TIME` | `PAGE_EDIT_TIME` |
| `PAGE_SETTINGS` | `B` on `SPEED` | `PAGE_EDIT_SPEED` |
| `PAGE_SETTINGS` | `B` on `DONE` | `PAGE_HOME` |
| `PAGE_EDIT_TIME` | `KEY_EVENT_B_SINGLE` | `PAGE_SETTINGS` |
| `PAGE_EDIT_SPEED` | `KEY_EVENT_B_SINGLE` | `PAGE_SETTINGS` |
| `PAGE_RUNNING` | `KEY_EVENT_B_SINGLE` | `PAGE_PAUSED` |
| `PAGE_RUNNING` | timer reaches zero | `PAGE_COMPLETE` |
| `PAGE_RUNNING` | `KEY_EVENT_A_HOLD` | `PAGE_HOME` |
| `PAGE_PAUSED` | `KEY_EVENT_B_SINGLE` | `PAGE_RUNNING` |
| `PAGE_PAUSED` | `KEY_EVENT_A_HOLD` | `PAGE_HOME` |
| `PAGE_COMPLETE` | `KEY_EVENT_B_SINGLE` | `PAGE_HOME` |

Note:

- `PAGE_ERROR` is intentionally not part of the first-version normal flow

### 13.12 Process Transition Rules

Recommended process transition table:

| From | Event / Condition | To |
| --- | --- | --- |
| `PROCESS_IDLE` | start from `HOME` | `PROCESS_RUNNING` |
| `PROCESS_RUNNING` | `B single` on running page | `PROCESS_PAUSED` |
| `PROCESS_RUNNING` | `A hold` on running page | `PROCESS_IDLE` |
| `PROCESS_RUNNING` | remaining time reaches zero | `PROCESS_COMPLETE` |
| `PROCESS_PAUSED` | `B single` on paused page | `PROCESS_RUNNING` |
| `PROCESS_PAUSED` | `A hold` on paused page | `PROCESS_IDLE` |
| `PROCESS_COMPLETE` | `B single` on complete page | `PROCESS_IDLE` |
| `PROCESS_IDLE` | enter manual jog | `PROCESS_MANUAL_JOG` |
| `PROCESS_MANUAL_JOG` | exit manual jog | `PROCESS_IDLE` |

### 13.13 Page Handler Model

Recommended top-level dispatch:

```c
void app_handle_event(AppState *app, KeyEvent event)
{
    switch(app->page)
    {
        case PAGE_HOME:
            page_home_handle(app, event);
            break;

        case PAGE_SETTINGS:
            page_settings_handle(app, event);
            break;

        case PAGE_EDIT_TIME:
            page_edit_time_handle(app, event);
            break;

        case PAGE_EDIT_SPEED:
            page_edit_speed_handle(app, event);
            break;

        case PAGE_RUNNING:
            page_running_handle(app, event);
            break;

        case PAGE_PAUSED:
            page_paused_handle(app, event);
            break;

        case PAGE_COMPLETE:
            page_complete_handle(app, event);
            break;

        case PAGE_MANUAL_JOG:
            page_manual_jog_handle(app, event);
            break;

        default:
            break;
    }
}
```

This keeps page-specific logic isolated and easy to test.

### 13.14 Time Tick Events

Besides key events, the app also needs periodic time-based updates.

Recommended internal periodic signals:

- `1ms tick`
  - key scan
  - debounce timing
  - hold timing
  - double-click window timing
- `100ms tick`
  - optional UI animation or blink
- `1s tick`
  - countdown decrement while running

Recommended internal software events:

```c
typedef enum
{
    APP_TICK_NONE = 0,
    APP_TICK_1MS,
    APP_TICK_100MS,
    APP_TICK_1S,
} AppTickEvent;
```

Implementation rule:

- do not decrement countdown inside the render function
- do not decrement countdown directly inside raw GPIO interrupt
- only update countdown in a controlled periodic timer path

### 13.15 Time Editing Rules

Target time rules:

- storage unit: seconds
- display format: `MM:SS`
- minimum recommended value: `10s`
- maximum recommended value: `59:59` for first version

Recommended edit behavior:

- `A single`: `-1s`
- `A double`: `-10s`
- `C single`: `+1s`
- `C double`: `+10s`
- clamp to configured min/max

Example helper functions:

```c
uint16_t time_add_sec_clamped(uint16_t value, uint16_t delta, uint16_t max_value);
uint16_t time_sub_sec_clamped(uint16_t value, uint16_t delta, uint16_t min_value);
```

### 13.16 Speed Editing Rules

Recommended speed rules:

- storage unit: percent
- minimum: `0`
- maximum: `100`
- first-version single-step increment: `1`

Recommended edit behavior:

- `A single`: `-1%`
- `C single`: `+1%`
- clamp to `0..100`

### 13.17 Motor Command Abstraction

Do not let UI pages control GPIO pins directly.

Recommended motor command layer:

```c
typedef enum
{
    MOTOR_CMD_STOP = 0,
    MOTOR_CMD_RUN_FWD,
    MOTOR_CMD_RUN_REV,
    MOTOR_CMD_BRAKE,
} MotorCommand;
```

Recommended API:

```c
void motor_apply_command(MotorCommand cmd, uint8_t speed_percent);
```

Examples:

- `PROCESS_IDLE`
  - apply `MOTOR_CMD_STOP`
- `PROCESS_RUNNING`
  - apply `MOTOR_CMD_RUN_FWD` with configured speed
- `PROCESS_PAUSED`
  - apply `MOTOR_CMD_STOP`
- `PROCESS_MANUAL_JOG`
  - apply command according to jog page state

### 13.18 Renderer Input Model

Renderer should read only prepared UI data and not mutate control state.

Recommended rendering inputs:

- active `page`
- `target_time_sec`
- `remaining_time_sec`
- `speed_percent`
- `settings_cursor`
- `process`
- jog values

Recommended renderer pattern:

```c
void ui_render(const AppState *app)
{
    switch(app->page)
    {
        case PAGE_HOME:
            render_home(app);
            break;
        case PAGE_SETTINGS:
            render_settings(app);
            break;
        case PAGE_EDIT_TIME:
            render_edit_time(app);
            break;
        case PAGE_EDIT_SPEED:
            render_edit_speed(app);
            break;
        case PAGE_RUNNING:
            render_running(app);
            break;
        case PAGE_PAUSED:
            render_paused(app);
            break;
        case PAGE_COMPLETE:
            render_complete(app);
            break;
        case PAGE_MANUAL_JOG:
            render_manual_jog(app);
            break;
        default:
            break;
    }
}
```

### 13.19 First-Version Implementation Checklist

Required for first-version firmware:

- page enum
- process enum
- setting item enum
- key event enum
- app state structure
- page transition handling
- process transition handling
- `1s` countdown update
- `A/C` double-click handling in `PAGE_EDIT_TIME`
- `A hold` stop handling in `PAGE_RUNNING` and `PAGE_PAUSED`
- `A+B+C` combo entry to `PAGE_MANUAL_JOG`

Can be deferred:

- full error page integration
- advanced fault event routing
- continuous hold-repeat adjustment
- reverse direction in normal process

### 13.20 Recommended File Responsibilities

Suggested future code split in `filmprocesser/src`:

- `app_state.h/.c`
  - enums
  - state structure
  - app init
- `keys.h/.c`
  - key scan and key event generation
- `ui_pages.h/.c`
  - page event handlers
- `ui_render.h/.c`
  - SSD1306 page drawing
- `process.h/.c`
  - countdown and process actions
- `motor.h/.c`
  - DRV8871 control

This structure keeps the first version maintainable without overengineering.

## 14. Wiring Guide

This section is the first practical wiring baseline for prototype assembly.

### 12.1 Power Domains

Recommended prototype power architecture:

- `12V` rail
  - DRV8871 motor power input
  - motor load only
- `3.3V` rail
  - CH32V003 board logic
  - OLED logic supply
  - DRV8871 logic-side `VIN`

Do not power the motor from the MCU `3.3V` rail.

Recommended power chain:

- external `12V` adapter or bench supply
- `12V` directly to DRV8871 `VM+ / VM-`
- `12V` down-converted to `3.3V` through a regulator for MCU and OLED

If your current minimum board already has a stable `3.3V` regulator input path, keep using that logic rail and only add the `12V` motor rail externally.

### 12.2 Common Ground Rule

All grounds must be common:

- MCU ground
- DRV8871 logic ground
- DRV8871 motor power ground
- OLED ground
- button ground

Recommended rule:

- star the high-current motor return and MCU logic ground into one solid ground reference point
- avoid routing motor current through thin logic ground traces

### 12.3 CH32V003 Main Wiring Table

| MCU pin | External connection | Notes |
| --- | --- | --- |
| `PD2` | DRV8871 `IN1` | `TIM1_CH1`, PWM output |
| `PD4` | DRV8871 `IN2` | direction/control |
| `PD5` | Buzzer input | active buzzer control |
| `PD0` | Button 1 | active low, with pull-up |
| `PC3` | Button 2 | active low, with pull-up |
| `PC4` | Button 3 | active low, with pull-up |
| `PC1` | OLED `SDA` | I2C data |
| `PC2` | OLED `SCL` | I2C clock |
| `PD1` | debug `SWIO` | keep accessible |
| `PD7` | `NRST` | keep accessible |
| `VDD` | `3.3V` | MCU supply |
| `VSS` | `GND` | MCU ground |

### 12.4 DRV8871 Module Wiring

| DRV8871 module pin | Connect to | Notes |
| --- | --- | --- |
| `VM+` | external `12V` positive | motor power input |
| `VM-` | external power ground | motor power return |
| `OUT1` | motor terminal A | swap with OUT2 if desired direction is reversed |
| `OUT2` | motor terminal B | swap with OUT1 if desired direction is reversed |
| `GND` | MCU ground | logic common ground |
| `VIN` | `3.3V` logic rail | logic input supply |
| `IN1` | `PD2` | PWM/control line |
| `IN2` | `PD4` | direction/control line |

Recommended first prototype default:

- use only one motor rotation direction first
- if rotation is opposite of expectation, swap `OUT1` and `OUT2` or invert the software convention

### 12.5 DRV8871 Power Decoupling

Place additional capacitance physically close to the DRV8871 module power input:

- `220uF to 470uF` electrolytic capacitor across `VM+` and `VM-`
- `0.1uF` ceramic capacitor across `VM+` and `VM-`

Purpose:

- reduce motor startup voltage dip
- reduce supply ripple
- reduce MCU reset risk during motor transients

### 12.6 OLED Wiring

Assume first prototype uses an `I2C OLED` module such as `SSD1306` or `SH1106`.

Recommended connections:

| OLED pin | Connect to | Notes |
| --- | --- | --- |
| `VCC` | `3.3V` | confirm module supports 3.3V |
| `GND` | `GND` | logic ground |
| `SDA` | `PC1` | I2C data |
| `SCL` | `PC2` | I2C clock |

If the OLED module includes onboard pull-ups, do not add strong duplicate pull-ups blindly.
If the module does not include them, add:

- `4.7k` pull-up from `SDA` to `3.3V`
- `4.7k` pull-up from `SCL` to `3.3V`

### 12.7 Button Wiring

Recommended button wiring mode:

- one side of each button to GPIO input
- the other side of each button to `GND`
- use internal pull-up in firmware, or add external `10k` pull-up to `3.3V`

Recommended mapping:

| Button | MCU pin | Mode |
| --- | --- | --- |
| Button 1 | `PD0` | active low |
| Button 2 | `PC3` | active low |
| Button 3 | `PC4` | active low |

Optional hardware debounce:

- `100nF` capacitor from each button signal to ground

For the first prototype, software debounce is usually sufficient, so the capacitor is optional.

### 12.8 Debug and Reset Wiring

Must expose these signals:

| Signal | Connect to | Notes |
| --- | --- | --- |
| `SWIO` | `PD1` | debugger/programmer |
| `NRST` | `PD7` | reset/programming reliability |
| `3.3V` | board supply | debugger reference |
| `GND` | board ground | debugger reference |

Recommended reset network:

- `NRST` pull-up as provided by board or MCU environment
- optional `0.1uF` capacitor to ground if your board does not already implement reset conditioning

### 12.9 Minimum Prototype Interconnect Summary

If wiring by jumper first, the minimum set is:

- `12V+` -> DRV8871 `VM+`
- `12V-` -> DRV8871 `VM-`
- `MCU GND` -> DRV8871 `GND`
- `MCU 3.3V` -> DRV8871 `VIN`
- `PD2` -> DRV8871 `IN1`
- `PD4` -> DRV8871 `IN2`
- `PD5` -> active buzzer control input
- `DRV8871 OUT1/OUT2` -> motor two wires
- `PC1/PC2` -> OLED `SDA/SCL`
- `PD0/PC3/PC4` -> three buttons to ground
- `PD1/PD7` kept for debug/reset

### 12.10 Bring-up Order

Recommended hardware bring-up order:

1. power MCU only, no motor connected
2. verify `3.3V` logic and debug access
3. connect OLED and verify display
4. connect buttons and verify input events
5. connect DRV8871 logic only
6. connect `12V` motor power
7. connect motor
8. start with low PWM duty and one direction only

This order reduces failure surface during early testing.

## 15. Current Decision

Current architecture decision for the first prototype:

- `CH32V003` 20-pin package
- internal `HSI`
- `20GA-130 12V 73:1` brushed DC metal gearmotor, no encoder
- selected driver: `DRV8871` module
- `TIM1` on `PD2` for motor `IN1/PWM`
- `PD4` for motor `IN2`
- `PD5` for active buzzer
- `I2C OLED` on `PC1/PC2`
- three buttons on `PD0/PC3/PC4`
- preserve `PD1` and `PD7` for debug/reset
- reserve other GPIO for future sensors and indicators

This is the recommended baseline for both schematic work and initial firmware implementation.
