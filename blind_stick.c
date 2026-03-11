/*
 * ============================================================
 *  blind_stick.c  –  Blind Stick for Visually Impaired
 * ============================================================
 *  DESCRIPTION:
 *    A smart walking-stick aid that continuously measures the
 *    distance to the nearest obstacle via an HC-SR04 ultrasonic
 *    sensor and alerts the user through three escalating outputs:
 *
 *      • LED          – visual (caregiver / low-vision user)
 *      • Buzzer       – audible beep pattern
 *      • Vibration    – haptic feedback (primary sense)
 *
 *    Three alert zones:
 *      ┌──────────────┬──────────────────────────────────────┐
 *      │  Zone        │  Distance        │  Behaviour        │
 *      ├──────────────┼──────────────────┼───────────────────┤
 *      │  NOTICE      │  80 – 200 cm     │  Single LED blink │
 *      │  WARNING     │  30 –  80 cm     │  Slow beep+vibrate│
 *      │  CRITICAL    │   0 –  30 cm     │  Rapid burst all  │
 *      └──────────────┴──────────────────┴───────────────────┘
 *
 *  MCU  : ATmega328P  (16 MHz, 5 V)
 *  COMPILER: avr-gcc  (C99)
 *  BUILD : avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL
 *                  -std=c99 -O2 -Wall -o blind_stick.elf blind_stick.c
 *
 *  CIRCUIT CONNECTIONS:
 *    HC-SR04  VCC  → 5 V
 *    HC-SR04  GND  → GND
 *    HC-SR04  TRIG → PB0 (D8)
 *    HC-SR04  ECHO → PB1 (D9)   [3.3 V divider recommended]
 *    Buzzer+  → PD5 (D5) via 100 Ω + NPN (BC547)
 *    Vib-motor → PD6 (D6) via NPN + flyback diode
 *    LED anode → PD7 (D7) via 220 Ω resistor
 *
 * ============================================================
 *  Author : Embedded Systems Project
 *  Version: 1.0.0
 * ============================================================
 */

#include "blind_stick.h"

/* ─────────────────────────────────────────────────────────
   GLOBAL STATE
   ───────────────────────────────────────────────────────── */
static volatile StickState g_state = {
    .distance_cm      = 0,
    .zone             = ZONE_SAFE,
    .measurement_count = 0,
    .sensor_ok        = true
};

/* ─────────────────────────────────────────────────────────
   HARDWARE INITIALISATION
   ───────────────────────────────────────────────────────── */

/**
 * @brief  Configure all GPIO pins and call peripheral inits.
 */
void hardware_init(void)
{
    /* Trigger pin → OUTPUT, start LOW */
    TRIG_DDR  |=  (1 << TRIG_PIN);
    TRIG_PORT &= ~(1 << TRIG_PIN);

    /* Echo pin → INPUT, no pull-up */
    ECHO_DDR  &= ~(1 << ECHO_PIN);
    ECHO_PORT &= ~(1 << ECHO_PIN);

    /* Buzzer → OUTPUT, start OFF */
    BUZZ_DDR  |=  (1 << BUZZ_PIN);
    BUZZ_PORT &= ~(1 << BUZZ_PIN);

    /* Vibration motor → OUTPUT, start OFF */
    VIB_DDR   |=  (1 << VIB_PIN);
    VIB_PORT  &= ~(1 << VIB_PIN);

    /* Warning LED → OUTPUT, start OFF */
    LED_DDR   |=  (1 << LED_PIN);
    LED_PORT  &= ~(1 << LED_PIN);

    timer0_pwm_init();   /* PWM for buzzer & vibration motor */
    timer1_init();       /* Free-running µs counter          */

    sei();               /* Enable global interrupts          */
}

/* ─────────────────────────────────────────────────────────
   TIMER 0 – Phase-correct PWM on OC0A (PD6) & OC0B (PD5)
   ───────────────────────────────────────────────────────── */

/**
 * @brief  Initialise Timer0 for 8-bit phase-correct PWM.
 *         Frequency ≈ 16 000 000 / (2 × 64 × 255) ≈ 490 Hz
 *         Both channels start with duty = 0 (off).
 */
void timer0_pwm_init(void)
{
    /* Phase-correct PWM, non-inverting on both channels */
    TCCR0A = (1 << COM0A1) | (1 << COM0B1) | (1 << WGM00);

    /* Prescaler = 64 */
    TCCR0B = (1 << CS01) | (1 << CS00);

    OCR0A = 0;   /* Vibration motor duty (PD6) */
    OCR0B = 0;   /* Buzzer duty        (PD5) */
}

/* ─────────────────────────────────────────────────────────
   TIMER 1 – 1 µs free-running counter (used for echo timing)
   ───────────────────────────────────────────────────────── */

/**
 * @brief  Configure Timer1 as a 1 µs tick counter.
 *         Prescaler = 8  →  tick = 8 / 16 000 000 = 0.5 µs
 *         We read TCNT1 and multiply by 0.5 to get µs.
 *         (Or prescaler = 16 for direct µs on 16 MHz, but 8
 *          gives finer resolution with easy 0.5 µs scaling.)
 *         Here we use prescaler = 8 and count in half-µs units,
 *         then divide by 2 when needed.
 */
void timer1_init(void)
{
    TCCR1A = 0x00;                  /* Normal mode */
    TCCR1B = (1 << CS11);           /* Prescaler = 8 → 0.5 µs per tick */
    TCNT1  = 0;
}

/* ─────────────────────────────────────────────────────────
   ULTRASONIC SENSOR  (HC-SR04)
   ───────────────────────────────────────────────────────── */

/**
 * @brief  Fire a 10 µs trigger pulse, wait for echo, and
 *         calculate distance in centimetres.
 *
 * @return Distance in cm (0 = timeout / no echo, max ~400 cm)
 */
uint16_t ultrasonic_measure_cm(void)
{
    uint32_t echo_ticks = 0;

    /* ── 1. Send 10 µs trigger pulse ── */
    TRIG_PORT |=  (1 << TRIG_PIN);
    _delay_us(TRIG_PULSE_US);
    TRIG_PORT &= ~(1 << TRIG_PIN);

    /* ── 2. Wait for ECHO to go HIGH (with timeout) ── */
    TCNT1 = 0;
    while (!(ECHO_PPIN & (1 << ECHO_PIN)))
    {
        /* Each tick = 0.5 µs, TIMEOUT_US × 2 ticks */
        if (TCNT1 > (TIMEOUT_US * 2UL))
        {
            g_state.sensor_ok = false;
            return 0;            /* Sensor not responding */
        }
    }

    /* ── 3. Measure HIGH duration ── */
    TCNT1 = 0;
    while (ECHO_PPIN & (1 << ECHO_PIN))
    {
        if (TCNT1 > (TIMEOUT_US * 2UL))
            break;               /* Object beyond range (~4 m) */
    }
    echo_ticks = TCNT1;

    /* ── 4. Convert ticks → µs → cm ── */
    /* echo_us = echo_ticks / 2  (0.5 µs per tick)            */
    /* distance_cm = echo_us / 58                              */
    uint32_t echo_us = echo_ticks / 2UL;
    uint16_t dist_cm = (uint16_t)(echo_us / SPEED_OF_SOUND_DIV);

    g_state.sensor_ok = true;
    return dist_cm;
}

/**
 * @brief  Classify measured distance into an AlertZone.
 *
 * @param  dist_cm  Distance in centimetres
 * @return Corresponding AlertZone enum value
 */
AlertZone classify_distance(uint16_t dist_cm)
{
    if (dist_cm == 0)                    return ZONE_SAFE;     /* Sensor error – stay silent */
    if (dist_cm < DIST_CRITICAL)         return ZONE_CRITICAL;
    if (dist_cm < DIST_WARNING)          return ZONE_WARNING;
    if (dist_cm < DIST_SAFE)             return ZONE_NOTICE;
    return ZONE_SAFE;
}

/* ─────────────────────────────────────────────────────────
   OUTPUT CONTROL – LOW-LEVEL
   ───────────────────────────────────────────────────────── */

/**
 * @brief  Turn buzzer ON at given PWM duty (0–255).
 */
void buzzer_on(uint8_t duty)
{
    OCR0B = duty;
}

/**
 * @brief  Turn buzzer OFF.
 */
void buzzer_off(void)
{
    OCR0B = 0;
}

/**
 * @brief  Turn vibration motor ON at given PWM duty (0–255).
 */
void vibration_on(uint8_t duty)
{
    OCR0A = duty;
}

/**
 * @brief  Turn vibration motor OFF.
 */
void vibration_off(void)
{
    OCR0A = 0;
}

/**
 * @brief  Turn warning LED ON.
 */
void led_on(void)
{
    LED_PORT |=  (1 << LED_PIN);
}

/**
 * @brief  Turn warning LED OFF.
 */
void led_off(void)
{
    LED_PORT &= ~(1 << LED_PIN);
}

/**
 * @brief  Silence / extinguish all alert outputs immediately.
 */
void all_outputs_off(void)
{
    buzzer_off();
    vibration_off();
    led_off();
}

/* ─────────────────────────────────────────────────────────
   ALERT PATTERNS – HIGH-LEVEL
   ───────────────────────────────────────────────────────── */

/**
 * @brief  CRITICAL zone alert  (< 30 cm)
 *         Rapid triple-burst: full vibration + loud buzzer + LED.
 *
 *  Pattern: ▐▌ ▐▌ ▐▌  (three short bursts, fast cadence)
 */
void alert_critical(void)
{
    for (uint8_t i = 0; i < CRIT_BURSTS; i++)
    {
        buzzer_on(BUZZ_DUTY);
        vibration_on(VIB_DUTY_FULL);
        led_on();
        _delay_ms(CRIT_BEEP_ON_MS);

        buzzer_off();
        vibration_off();
        led_off();
        _delay_ms(CRIT_BEEP_OFF_MS);
    }
}

/**
 * @brief  WARNING zone alert  (30–80 cm)
 *         Single slow pulse: mild vibration + buzzer + LED.
 *
 *  Pattern: ▐────▌  (one medium-length burst)
 */
void alert_warning(void)
{
    buzzer_on(BUZZ_DUTY);
    vibration_on(VIB_DUTY_MILD);
    led_on();
    _delay_ms(WARN_BEEP_ON_MS);

    buzzer_off();
    vibration_off();
    led_off();
    _delay_ms(WARN_BEEP_OFF_MS);
}

/**
 * @brief  NOTICE zone alert  (80–200 cm)
 *         Brief LED-only blink – gentle awareness without alarm.
 *
 *  Pattern:  ·  (short LED flash)
 */
void alert_notice(void)
{
    led_on();
    _delay_ms(NOTICE_BLINK_MS);
    led_off();
}

/* ─────────────────────────────────────────────────────────
   ZONE DISPATCHER
   ───────────────────────────────────────────────────────── */

/**
 * @brief  Dispatch the appropriate alert function for the
 *         current zone, or silence all outputs if safe.
 *
 * @param  zone  Current AlertZone
 */
void process_zone(AlertZone zone)
{
    switch (zone)
    {
        case ZONE_CRITICAL:
            alert_critical();
            break;

        case ZONE_WARNING:
            alert_warning();
            break;

        case ZONE_NOTICE:
            alert_notice();
            break;

        case ZONE_SAFE:
        default:
            all_outputs_off();
            break;
    }
}

/* ─────────────────────────────────────────────────────────
   STARTUP SELF-TEST
   ───────────────────────────────────────────────────────── */

/**
 * @brief  Fire all outputs briefly on boot to verify hardware.
 *         User hears one beep + feels one vibration + sees LED.
 */
static void self_test(void)
{
    led_on();
    buzzer_on(BUZZ_DUTY);
    vibration_on(VIB_DUTY_MILD);
    _delay_ms(300);
    all_outputs_off();
    _delay_ms(200);

    /* Second blink confirms sensor poll will begin */
    led_on();
    _delay_ms(150);
    led_off();
}

/* ─────────────────────────────────────────────────────────
   MAIN
   ───────────────────────────────────────────────────────── */

/**
 * @brief  Entry point.
 *
 *  Loop logic:
 *   1. Measure distance  (HC-SR04)
 *   2. Classify into zone
 *   3. Produce alert matching the zone
 *   4. Short idle delay before next measurement
 *   5. Repeat forever
 */
int main(void)
{
    hardware_init();
    self_test();

    while (1)
    {
        /* ── Measure ── */
        uint16_t dist = ultrasonic_measure_cm();
        g_state.distance_cm = dist;
        g_state.measurement_count++;

        /* ── Classify ── */
        AlertZone zone = classify_distance(dist);
        g_state.zone = zone;

        /* ── Alert ── */
        process_zone(zone);

        /* ── Brief idle before re-triggering sensor ── */
        /* (avoids ultrasonic echo contamination)       */
        all_outputs_off();
        _delay_ms(SENSOR_INTERVAL_MS);
    }

    return 0;   /* Never reached */
}
