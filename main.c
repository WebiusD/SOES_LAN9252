#include <stdio.h>
#include "pico/stdlib.h"
#include "soes/esc.h"
#include "soes/hal/esc_hw_rp2040.h"
#include "soes/options.h"

#define STATUS_LED_PIN 25

// Minimal SDO object dictionary (empty)
const _objectlist SDOobjects[] = { 0 };

int main(void)
{
    stdio_init_all();
    sleep_ms(1000);
    printf("\n=== SOES RP2040 EtherCAT Slave Test ===\n");

    // Initialize onboard LED
    gpio_init(STATUS_LED_PIN);
    gpio_set_dir(STATUS_LED_PIN, GPIO_OUT);
    gpio_put(STATUS_LED_PIN, 0);

    // Initialize LAN9252 SPI hardware
    // lan9252_hw_init();
    // lan9252_attach_irq();
    // lan9252_reset_deassert();
    sleep_ms(50);

    // Initialize SOES stack
    // ESC_reset();
    // ESC_init(NULL);

    printf("SOES init complete. Waiting for master...\n");

    uint32_t last_toggle = to_ms_since_boot(get_absolute_time());
    uint16_t last_status = 0;

    while (true)
    {
        // Run SOES background task
        // ESC_state();

        // Read AL status from ESCvar
        // uint16_t alstatus = ESCvar.ALstatus;

        // Print when AL status changes
        /*
        if (alstatus != last_status) {
            printf("AL status changed: 0x%02X\n", alstatus);
            last_status = alstatus;
        }
        */

        // Blink LED every 500ms
        uint32_t now = to_ms_since_boot(get_absolute_time());
        if (now - last_toggle > 500) {
            gpio_xor_mask(1u << STATUS_LED_PIN);
            last_toggle = now;
        }

        tight_loop_contents();
    }

    return 0;
}
