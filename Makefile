# ============================================================
#  Makefile – Blind Stick for Visually Impaired
#  Target: ATmega328P @ 16 MHz (Arduino Uno / Nano)
# ============================================================

MCU      = atmega328p
F_CPU    = 16000000UL
CC       = avr-gcc
OBJCOPY  = avr-objcopy
AVRDUDE  = avrdude

TARGET   = blind_stick
SRCS     = blind_stick.c
OBJS     = $(SRCS:.c=.o)

CFLAGS   = -mmcu=$(MCU) -DF_CPU=$(F_CPU) -std=c99 -O2 -Wall -Wextra \
           -ffunction-sections -fdata-sections

LDFLAGS  = -mmcu=$(MCU) -Wl,--gc-sections

# Programmer settings (Arduino as ISP / USBasp)
PROGRAMMER = arduino
PORT       = /dev/ttyUSB0
BAUD       = 115200

# ── Build targets ──────────────────────────────────────────

all: $(TARGET).hex

$(TARGET).elf: $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^
	avr-size --format=avr --mcu=$(MCU) $@

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

# ── Flash to MCU ───────────────────────────────────────────

flash: $(TARGET).hex
	$(AVRDUDE) -c $(PROGRAMMER) -p $(MCU) -P $(PORT) -b $(BAUD) \
	           -D -U flash:w:$<:i

# ── Disassembly (debugging aid) ───────────────────────────

disasm: $(TARGET).elf
	avr-objdump -d $< | less

# ── Clean ──────────────────────────────────────────────────

clean:
	rm -f $(OBJS) $(TARGET).elf $(TARGET).hex

.PHONY: all flash disasm clean
