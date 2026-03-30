/*
 * main.c
 * Hail Detection System - Software Prototype
 * ECE3375 - DE10-Standard ARM Cortex-A9
 *
 * What this prototype demonstrates:
 *   1. Threshold trigger  - potentiometer on ADC simulates piezoelectric impact sensor
 *   2. Hysteresis timer   - 10 second countdown using A9 private timer
 *   3. Hail classification - LUT maps ADC value to hail category
 *
 * What is stubbed (would work on real hardware, not simulated here):
 *   - I2C read from ADXL345 (stands in for BME280 atmospheric sensor)
 *   - Square wave timer velocity (stands in for 24GHz radar Doppler input)
 *
 * Hardware:
 *   - Potentiometer on ADC channel 0 = simulated hail impact sensor
 *   - A9 private timer = 10 second hysteresis countdown
 *   - LEDR0 = active/sleep indicator (on = active, off = sleep)
 *   - HEX displays = show SLEEp or hail category
 */

/* ── Memory-mapped peripheral addresses (from address_map_arm.h) ──── */
#define LEDR_BASE           0xFF200000
#define HEX3_HEX0_BASE      0xFF200020
#define HEX5_HEX4_BASE      0xFF200030
#define ADC_BASE            0xFF204000
#define MPCORE_PRIV_TIMER   0xFFFEC600
#define I2C0_BASE           0xFFC04000   /* for ADXL345 stub */
#define TIMER_BASE          0xFF202000   /* for radar square wave stub */

/* ── Seven segment display patterns ─────────────────────────────── */
#define SEG_S     0x6D
#define SEG_L     0x38
#define SEG_E     0x79
#define SEG_P     0x73
#define SEG_A     0x77
#define SEG_b     0x7C
#define SEG_G     0x3D
#define SEG_n     0x54
#define SEG_BLANK 0x00

/* ── ADC bands for hail classification ───────────────────────────
 * ADC is 12-bit (0-4095), divided into 4 equal bands:
 *   0    - 1023  = below threshold, sleep
 *   1024 - 2047  = SMALL hail
 *   2048 - 3071  = MEDIUM hail
 *   3072 - 4095  = LARGE hail
 */
#define THRESHOLD_SLEEP     1023
#define THRESHOLD_SMALL     2047
#define THRESHOLD_MEDIUM    3071

/* ── Hysteresis countdown ────────────────────────────────────────
 * 10 seconds for demo (would be 300 seconds in real deployment)
 */
#define COUNTDOWN_SECONDS   10

/* ── Hail categories ─────────────────────────────────────────── */
#define HAIL_NONE   0
#define HAIL_SMALL  1
#define HAIL_MEDIUM 2
#define HAIL_LARGE  3

/* ══════════════════════════════════════════════════════════════════
 * ADC
 * Same pattern as Lab 3 - reads channel 0 (potentiometer)
 * Returns 12-bit value (0-4095), or -1 if not ready
 * ══════════════════════════════════════════════════════════════════ */
int adc_read(void)
{
    volatile int *update = (volatile int *)(ADC_BASE + 0x04);
    volatile int *ch0    = (volatile int *)(ADC_BASE + 0x00);

    /* Trigger a new conversion */
    *update = 1;

    /* Small delay for conversion to complete */
    volatile int i;
    for (i = 0; i < 500; i++);

    int result = *ch0;

    /* Bit 15 is the valid/done flag, bits 11:0 are the result */
    if (result & (1 << 15))
        return result & 0xFFF;

    return -1;
}

/* ══════════════════════════════════════════════════════════════════
 * TIMER
 * Same pattern as Lab 2 - A9 private timer, 1 second ticks
 * Timer clock = 200 MHz, so load = 200,000,000 - 1 for 1 second
 * ══════════════════════════════════════════════════════════════════ */
void timer_init(void)
{
    volatile int *load    = (volatile int *)(MPCORE_PRIV_TIMER + 0x00);
    volatile int *control = (volatile int *)(MPCORE_PRIV_TIMER + 0x08);
    volatile int *status  = (volatile int *)(MPCORE_PRIV_TIMER + 0x0C);

    *control = 0x00;         /* stop timer */
    *load    = 199999999;    /* 200MHz - 1 = 1 second */
    *status  = 0x01;         /* clear any existing timeout flag */
    *control = 0x03;         /* enable + auto-reload */
}

/* Returns 1 if 1 second has passed, 0 otherwise */
int timer_tick(void)
{
    volatile int *status = (volatile int *)(MPCORE_PRIV_TIMER + 0x0C);
    if (*status & 0x01)
    {
        *status = 0x01;   /* clear flag by writing 1 */
        return 1;
    }
    return 0;
}

/* ══════════════════════════════════════════════════════════════════
 * RADAR STUB
 * In the real system, TIMER_BASE (0xFF202000) would generate a
 * square wave at a frequency proportional to the Doppler shift
 * of falling hail. The software would read back that frequency
 * and compute velocity using:
 *   v = (fd * c) / (2 * f_carrier)
 *   where f_carrier = 24GHz, c = 3x10^8 m/s
 *
 * For this prototype we return a fixed 20 m/s.
 * ══════════════════════════════════════════════════════════════════ */
int radar_get_velocity(void)
{
    /* STUB - real implementation would read square wave period
     * from TIMER_BASE and convert to velocity using Doppler formula */
    return 20;
}

/* ══════════════════════════════════════════════════════════════════
 * BME280 / I2C STUB
 * In the real system, I2C0 (0xFFC04000) would talk to the BME280
 * to read temperature, pressure, and humidity.
 * The ADXL345 accelerometer already on the board shares this I2C
 * bus at address 0xA6 and could be used to verify the I2C driver.
 *
 * For this prototype we return a fixed temperature of 5 degrees C.
 * ══════════════════════════════════════════════════════════════════ */
int bme280_get_temperature(void)
{
    /* STUB - real implementation would write to I2C0_BASE to
     * initiate a read from BME280 register 0xFA and return result */
    return 5;
}

/* ══════════════════════════════════════════════════════════════════
 * HAIL CLASSIFICATION LUT
 * Maps (adc_band, velocity_band) to a hail category.
 *
 * Rows = ADC band  (0=none, 1=small, 2=medium, 3=large)
 * Cols = velocity  (0=slow <10ms, 1=medium <25ms, 2=fast 25+ms)
 *
 * Since radar stub returns 20 m/s (middle column), turning the
 * potentiometer is what drives the category change in this demo.
 * In the real system both inputs would vary independently.
 * ══════════════════════════════════════════════════════════════════ */
const int HAIL_LUT[4][3] = {
    /* vel:  slow         medium        fast        */
    { HAIL_NONE,   HAIL_NONE,   HAIL_NONE   },  /* adc: none   */
    { HAIL_NONE,   HAIL_SMALL,  HAIL_SMALL  },  /* adc: small  */
    { HAIL_SMALL,  HAIL_MEDIUM, HAIL_MEDIUM },  /* adc: medium */
    { HAIL_MEDIUM, HAIL_LARGE,  HAIL_LARGE  }   /* adc: large  */
};

int hail_classify(int adc_value, int velocity)
{
    /* Determine ADC band */
    int adc_band;
    if      (adc_value <= THRESHOLD_SLEEP)  adc_band = 0;
    else if (adc_value <= THRESHOLD_SMALL)  adc_band = 1;
    else if (adc_value <= THRESHOLD_MEDIUM) adc_band = 2;
    else                                    adc_band = 3;

    /* Determine velocity band */
    int vel_band;
    if      (velocity < 10) vel_band = 0;
    else if (velocity < 25) vel_band = 1;
    else                    vel_band = 2;

    return HAIL_LUT[adc_band][vel_band];
}

/* ══════════════════════════════════════════════════════════════════
 * HEX DISPLAY
 * ══════════════════════════════════════════════════════════════════ */
void hex_show_sleep(void)
{
    volatile int *hex3_0 = (volatile int *)HEX3_HEX0_BASE;
    volatile int *hex5_4 = (volatile int *)HEX5_HEX4_BASE;

    /* HEX5-HEX0 shows "SLEEp " */
    *hex5_4 = (SEG_S << 8) | SEG_L;
    *hex3_0 = (SEG_E << 24) | (SEG_E << 16) | (SEG_P << 8) | SEG_BLANK;
}

void hex_show_category(int category)
{
    volatile int *hex3_0 = (volatile int *)HEX3_HEX0_BASE;
    volatile int *hex5_4 = (volatile int *)HEX5_HEX4_BASE;

    if (category == HAIL_SMALL)
    {
        /* HEX shows "SALL" - approximation of SMALL */
        *hex5_4 = (SEG_S << 8) | SEG_A;
        *hex3_0 = (SEG_L << 24) | (SEG_L << 16) | SEG_BLANK | SEG_BLANK;
    }
    else if (category == HAIL_MEDIUM)
    {
        /* HEX shows "nEb" - approximation of MED */
        *hex5_4 = SEG_BLANK;
        *hex3_0 = (SEG_n << 24) | (SEG_E << 16) | (SEG_b << 8) | SEG_BLANK;
    }
    else if (category == HAIL_LARGE)
    {
        /* HEX shows "LArGE" */
        *hex5_4 = (SEG_L << 8) | SEG_A;
        *hex3_0 = (SEG_G << 24) | (SEG_E << 16) | SEG_BLANK | SEG_BLANK;
    }
}

/* ══════════════════════════════════════════════════════════════════
 * MAIN
 * ══════════════════════════════════════════════════════════════════ */
int main(void)
{
    int active    = 0;   /* 0 = sleeping, 1 = active */
    int countdown = 0;   /* seconds remaining before returning to sleep */

    volatile int *leds = (volatile int *)LEDR_BASE;

    timer_init();
    hex_show_sleep();
    *leds = 0x00;

    while (1)
    {
        /* Read potentiometer (simulates piezo impact sensor) */
        int adc_val = adc_read();
        if (adc_val < 0) adc_val = 0;

        /* Get simulated radar velocity */
        int velocity = radar_get_velocity();

        /* Get simulated atmospheric temperature (unused visually, stub shown) */
        int temperature = bme280_get_temperature();

        /* Classify hail using LUT */
        int category = hail_classify(adc_val, velocity);

        if (category != HAIL_NONE)
        {
            /* Impact detected - wake up and reset the 10s countdown */
            active    = 1;
            countdown = COUNTDOWN_SECONDS;
            hex_show_category(category);
            *leds = 0x01;   /* LEDR0 on = active */
        }

        /* Every 1 second, decrement the countdown */
        if (active && timer_tick())
        {
            countdown--;

            if (countdown <= 0)
            {
                /* 10 seconds with no impact - go back to sleep */
                active = 0;
                hex_show_sleep();
                *leds = 0x00;   /* LEDR0 off = sleeping */
            }
        }
    }

    return 0;
}
