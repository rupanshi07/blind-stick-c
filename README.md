# Blind Stick for Visually Impaired – C Project

## Overview

A smart embedded C system for an obstacle-detecting walking stick. It uses an HC-SR04 ultrasonic sensor to continuously measure distance to nearby objects and alerts the visually impaired user through **three simultaneous feedback channels**:

| Channel | Component | Purpose |
|---|---|---|
| Haptic | Vibration Motor | Primary tactile alert |
| Auditory | Active Buzzer | Audible beep patterns |
| Visual | Red LED | For low-vision / caregiver |

---

## Alert Zones

```
  SAFE      NOTICE     WARNING    CRITICAL
  >200 cm   200–80 cm  80–30 cm   <30 cm
  ───────── ─────────── ─────────── ──────────
  Silent    LED blink  Slow beep  Rapid burst
                       + vibrate  + vibrate
                                  + LED
```

| Zone | Distance | Buzzer | Vibration | LED |
|---|---|---|---|---|
| SAFE | > 200 cm | OFF | OFF | OFF |
| NOTICE | 80 – 200 cm | OFF | OFF | Single blink |
| WARNING | 30 – 80 cm | 1 slow pulse | Mild (130/255) | ON during pulse |
| CRITICAL | < 30 cm | 3 rapid bursts | Full (255/255) | ON during bursts |

---

## Hardware Requirements

### Components
- ATmega328P microcontroller (Arduino Uno / Nano)
- HC-SR04 Ultrasonic Distance Sensor
- Active Buzzer (5 V)
- Vibration Motor (coin/disc type, 3–5 V)
- Red LED (5 mm)
- NPN Transistors × 2 (BC547 or 2N2222)
- Resistors: 220 Ω (LED), 1 kΩ × 2 (transistor base)
- Flyback diode (1N4007) across vibration motor
- Voltage divider for ECHO pin (2× 10 kΩ – optional but recommended)

### Pin Connections

```
ATmega328P (Arduino)     Component
─────────────────────────────────────────────────────
PB0  (D8)           →   HC-SR04  TRIG
PB1  (D9)           ←   HC-SR04  ECHO  [voltage divider]
PD5  (D5 / OC0B)    →   Buzzer   (via NPN transistor)
PD6  (D6 / OC0A)    →   Vibration Motor (via NPN + diode)
PD7  (D7)           →   LED anode (via 220 Ω resistor)
5 V                 →   HC-SR04  VCC
GND                 →   HC-SR04  GND, Buzzer–, Motor–, LED–
```

### Circuit Schematic (ASCII)

```
                 +5V
                  │
              HC-SR04
           ┌──────────┐
           │VCC   ECHO│──┬── 10kΩ ──→ PB1 (D9)
 PB0 (D8)──│TRIG   GND│  └── 10kΩ ──→ GND
           └──────────┘

                 +5V
                  │
               Motor
                 │
                 ├── [1N4007 flyback]
                 │
 PD6 ── 1kΩ ── B|
               E|── GND          (NPN BC547)
                 C
                 │
                GND

                 +5V
                  │
              Buzzer (+)
              Buzzer (−)
                 │
 PD5 ── 1kΩ ── B|NPN
               C── Buzzer
               E── GND

 PD7 ── 220Ω ── LED (+) ── LED (−) ── GND
```

---

## File Structure

```
blind_stick/
│
├── blind_stick.h      ← Pin defs, thresholds, prototypes
├── blind_stick.c      ← Full implementation + main()
├── Makefile           ← Build & flash automation
└── README.md          ← This file
```

---

## Build & Flash

### Prerequisites
```bash
sudo apt install gcc-avr avr-libc avrdude
```

### Compile
```bash
make
```

### Flash to Arduino/ATmega328P
```bash
make flash PORT=/dev/ttyUSB0
```

### Manual compile (without make)
```bash
avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -std=c99 -O2 -Wall \
        -o blind_stick.elf blind_stick.c

avr-objcopy -O ihex -R .eeprom blind_stick.elf blind_stick.hex
```

---

## How It Works – Program Flow

```
          ┌──────────────────────────────┐
          │         STARTUP              │
          │  hardware_init()             │
          │  timer0_pwm_init()           │
          │  timer1_init()               │
          │  self_test() ← 1 beep+buzz  │
          └──────────────┬───────────────┘
                         │
                         ▼
          ┌──────────────────────────────┐  ◄──────────────┐
          │   ultrasonic_measure_cm()    │                 │
          │   10µs TRIG pulse            │                 │
          │   Count echo HIGH duration   │                 │
          │   distance = echo_µs / 58    │                 │
          └──────────────┬───────────────┘                 │
                         │                                 │
                         ▼                                 │
          ┌──────────────────────────────┐                 │
          │   classify_distance(dist)    │                 │
          │                              │                 │
          │   dist < 30  → CRITICAL      │                 │
          │   dist < 80  → WARNING       │                 │
          │   dist < 200 → NOTICE        │                 │
          │   else       → SAFE          │                 │
          └──────────────┬───────────────┘                 │
                         │                                 │
                         ▼                                 │
          ┌──────────────────────────────┐                 │
          │      process_zone(zone)      │                 │
          │                              │                 │
          │  CRITICAL → alert_critical() │                 │
          │             3× rapid bursts  │                 │
          │             Buzz+Vib+LED     │                 │
          │                              │                 │
          │  WARNING  → alert_warning()  │                 │
          │             1× slow pulse    │                 │
          │             Buzz+Vib+LED     │                 │
          │                              │                 │
          │  NOTICE   → alert_notice()   │                 │
          │             LED blink only   │                 │
          │                              │                 │
          │  SAFE     → all_outputs_off()│                 │
          └──────────────┬───────────────┘                 │
                         │                                 │
                         ▼                                 │
          ┌──────────────────────────────┐                 │
          │   delay(60 ms)               │─────────────────┘
          │   (sensor cooldown)          │
          └──────────────────────────────┘
```

---

## Key Functions Reference

| Function | Description |
|---|---|
| `hardware_init()` | Configure GPIO, call timer inits, enable interrupts |
| `timer0_pwm_init()` | Phase-correct PWM on OC0A/OC0B for smooth motor/buzzer |
| `timer1_init()` | Free-running µs counter for echo measurement |
| `ultrasonic_measure_cm()` | Trigger HC-SR04, time echo, return distance cm |
| `classify_distance(d)` | Map cm value to AlertZone enum |
| `buzzer_on(duty)` | Set PWM duty on OC0B (0–255) |
| `vibration_on(duty)` | Set PWM duty on OC0A (0–255) |
| `alert_critical()` | 3 rapid bursts – all outputs at max |
| `alert_warning()` | 1 slow pulse – buzzer + mild vibration + LED |
| `alert_notice()` | Brief LED-only blink |
| `process_zone(zone)` | Dispatch correct alert for zone |
| `self_test()` | Boot-up hardware verification sequence |

---

## Customisation

Edit these `#define` values in `blind_stick.h` to tune behaviour:

```c
/* Distance thresholds (cm) */
#define DIST_CRITICAL   30U   /* Change danger boundary  */
#define DIST_WARNING    80U   /* Change caution boundary */
#define DIST_SAFE      200U   /* Change awareness range  */

/* Alert timing (ms) */
#define CRIT_BEEP_ON_MS   80U   /* Burst duration  */
#define WARN_BEEP_ON_MS  200U   /* Pulse duration  */

/* PWM intensity (0–255) */
#define VIB_DUTY_FULL   255U   /* Full vibration strength */
#define VIB_DUTY_MILD   130U   /* Mild vibration strength */
```

---

## Memory Footprint (ATmega328P)

| Section | Size |
|---|---|
| Flash (Program) | ~1.2 KB / 32 KB |
| SRAM (Data+BSS) | ~24 B / 2048 B |
| EEPROM | 0 B used |

Highly efficient – leaves ample space for future features (LCD, BLE module, GPS).

---

## Possible Enhancements

- **Water sensor** on the stick tip (puddle detection)
- **GPS + Bluetooth** module to broadcast location
- **I2C OLED** display for caregiver distance readout
- **Multiple sensors** (left/right side coverage)
- **Rechargeable Li-Ion** with charging circuit
- **Voice output** via DFPlayer mini MP3 module
