/*
 * ============================================================
 *  blind_stick.h  –  Blind Stick for Visually Impaired
 *  Header: pin definitions, thresholds, function prototypes
 * ============================================================
 *  MCU  : ATmega328P (Arduino Uno / Nano compatible)
 *  Clock: 16 MHz
 * ============================================================
 */

#ifndef BLIND_STICK_H
#define BLIND_STICK_H

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <stdint.h>
#include <stdbool.h>

/* ─────────────────────────────────────────────
   HARDWARE PIN MAPPING
   ───────────────────────────────────────────── */

/* Ultrasonic Sensor HC-SR04 */
#define TRIG_DDR    DDRB
#define TRIG_PORT   PORTB
#define TRIG_PIN    PB0          /* Digital pin 8  */

#define ECHO_DDR    DDRB
#define ECHO_PORT   PORTB
#define ECHO_PPIN   PINB
#define ECHO_PIN    PB1          /* Digital pin 9  */

/* Buzzer (active buzzer via NPN transistor) */
#define BUZZ_DDR    DDRD
#define BUZZ_PORT   PORTD
#define BUZZ_PIN    PD5          /* Digital pin 5 (OC0B – PWM) */

/* Vibration Motor (via NPN transistor) */
#define VIB_DDR     DDRD
#define VIB_PORT    PORTD
#define VIB_PIN     PD6          /* Digital pin 6 (OC0A – PWM) */

/* Warning LED (Red) */
#define LED_DDR     DDRD
#define LED_PORT    PORTD
#define LED_PIN     PD7          /* Digital pin 7  */

/* ─────────────────────────────────────────────
   DISTANCE THRESHOLDS  (centimetres)
   ───────────────────────────────────────────── */

#define DIST_CRITICAL   30U      /* < 30 cm  → DANGER  (rapid beep + full vibration) */
#define DIST_WARNING    80U      /* < 80 cm  → CAUTION (slow beep + mild vibration)  */
#define DIST_SAFE      200U      /* < 200 cm → NOTICE  (single blink)                */
/* > 200 cm → all outputs OFF                                                         */

/* ─────────────────────────────────────────────
   TIMING CONSTANTS  (ms)
   ───────────────────────────────────────────── */

#define TRIG_PULSE_US       10U   /* HC-SR04 trigger pulse width (µs)    */
#define SENSOR_INTERVAL_MS  60U   /* Measurement interval                 */
#define SPEED_OF_SOUND_DIV  58U   /* cm = echo_us / 58                    */
#define TIMEOUT_US        25000UL /* Max echo wait (~4 m)                 */

/* ─────────────────────────────────────────────
   ALERT BEHAVIOUR PARAMETERS
   ───────────────────────────────────────────── */

/* Critical zone – rapid burst */
#define CRIT_BEEP_ON_MS     80U
#define CRIT_BEEP_OFF_MS    60U
#define CRIT_BURSTS          3U

/* Warning zone – slow pulse */
#define WARN_BEEP_ON_MS    200U
#define WARN_BEEP_OFF_MS   300U
#define WARN_BURSTS          1U

/* Notice zone – LED blink only */
#define NOTICE_BLINK_MS    150U

/* ─────────────────────────────────────────────
   PWM DUTY-CYCLE VALUES  (0–255)
   ───────────────────────────────────────────── */

#define VIB_DUTY_FULL   255U     /* Full vibration (critical)  */
#define VIB_DUTY_MILD   130U     /* Mild vibration (warning)   */
#define BUZZ_DUTY       180U     /* ~70 % duty – audible tone  */

/* ─────────────────────────────────────────────
   DATA TYPES
   ───────────────────────────────────────────── */

typedef enum {
    ZONE_SAFE     = 0,
    ZONE_NOTICE   = 1,
    ZONE_WARNING  = 2,
    ZONE_CRITICAL = 3
} AlertZone;

typedef struct {
    uint16_t  distance_cm;       /* Last measured distance     */
    AlertZone zone;              /* Current alert zone         */
    uint32_t  measurement_count; /* Total measurements taken   */
    bool      sensor_ok;         /* Sensor health flag         */
} StickState;

/* ─────────────────────────────────────────────
   FUNCTION PROTOTYPES
   ───────────────────────────────────────────── */

/* Initialisation */
void hardware_init(void);
void timer0_pwm_init(void);
void timer1_init(void);

/* Sensor */
uint16_t ultrasonic_measure_cm(void);
AlertZone classify_distance(uint16_t dist_cm);

/* Alert outputs */
void buzzer_on(uint8_t duty);
void buzzer_off(void);
void vibration_on(uint8_t duty);
void vibration_off(void);
void led_on(void);
void led_off(void);
void all_outputs_off(void);

/* Alert patterns */
void alert_critical(void);
void alert_warning(void);
void alert_notice(void);

/* Main loop helper */
void process_zone(AlertZone zone);

#endif /* BLIND_STICK_H */
