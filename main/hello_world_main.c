#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "driver/touch_pad.h"

static const char *TAG = "TOUCH_SENSOR";

#define TOUCH_PAD_PIN    TOUCH_PAD_NUM4  // GPIO4 (T4)
#define LED_PIN          GPIO_NUM_2      // LED integrado (azul en muchas placas)

static uint16_t touch_threshold = 0;
static bool led_state = false;

static void init_led(void) {
    gpio_reset_pin(LED_PIN);
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(LED_PIN, 0); // apagado inicialmente
}

static void init_touch_pad(void) {
    esp_err_t err;

    // Inicializar subsistema touch
    err = touch_pad_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "touch_pad_init failed: %d", err);
        return;
    }

    // Configurar el pad táctil (umbral temporal 0 para solo lectura)
    touch_pad_config(TOUCH_PAD_PIN, 0);

    // Iniciar filtro (reduce ruido). 10 es un buen valor para empezar.
    touch_pad_filter_start(10);

    // Esperar un poco para estabilizar lecturas del filtro
    vTaskDelay(pdMS_TO_TICKS(200));

    // Calcular valor de referencia (promedio de varias lecturas sin tocar)
    uint32_t sum = 0;
    uint16_t val = 0;
    const int samples = 10;
    for (int i = 0; i < samples; ++i) {
        if (touch_pad_read(TOUCH_PAD_PIN, &val) == ESP_OK) {
            sum += val;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    uint16_t baseline = (uint16_t)(sum / samples);
    // Establecer umbral por debajo del baseline (al tocar el valor baja)
    touch_threshold = (uint16_t)(baseline * 80 / 100); // 80% del baseline
    if (touch_threshold == 0) touch_threshold = baseline > 50 ? baseline - 50 : baseline / 2;

    ESP_LOGI(TAG, "Touch baseline: %d  Threshold: %d", baseline, touch_threshold);
}

static void touch_task(void *pvParameter) {
    uint16_t current_value = 0;

    while (1) {
        if (touch_pad_read(TOUCH_PAD_PIN, &current_value) != ESP_OK) {
            ESP_LOGW(TAG, "Error leyendo touch");
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }

        bool touched = (current_value < touch_threshold);

        if (touched && !led_state) {
            led_state = true;
            gpio_set_level(LED_PIN, 1);
            ESP_LOGI(TAG, "TOQUE DETECTADO -> LED ON | Valor: %d", current_value);
        } else if (!touched && led_state) {
            led_state = false;
            gpio_set_level(LED_PIN, 0);
            ESP_LOGI(TAG, "TOQUE LIBERADO -> LED OFF | Valor: %d", current_value);
        }

        // Mensaje opcional con estado cada 300ms
        ESP_LOGD(TAG, "Touch: %d  Th: %d  LED: %s", current_value, touch_threshold, led_state ? "ON" : "OFF");

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void app_main(void) {
    ESP_LOGI(TAG, "Iniciando detector táctil (GPIO4) - LED en GPIO2");

    init_led();
    init_touch_pad();

    xTaskCreate(touch_task, "touch_task", 2048, NULL, 10, NULL);

    ESP_LOGI(TAG, "Listo: coloca el dedo sobre GPIO4 (T4) para encender el LED");
}