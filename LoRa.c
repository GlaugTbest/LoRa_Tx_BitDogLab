#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"

// === Configurações dos pinos (iguais ao que você passou) ===
#define SPI_PORT spi0
#define PIN_MISO 16
#define PIN_CS   17
#define PIN_SCK  18
#define PIN_MOSI 19
#define PIN_RST  20
#define PIN_DIO0 21 // Não usado (polling)

static inline void cs_select() {
    gpio_put(PIN_CS, 0);
}

static inline void cs_deselect() {
    gpio_put(PIN_CS, 1);
}

uint8_t lora_read_reg(uint8_t reg) {
    uint8_t buf[2];
    buf[0] = reg & 0x7F; // leitura
    buf[1] = 0x00;

    cs_select();
    spi_write_read_blocking(SPI_PORT, buf, buf, 2);
    cs_deselect();

    return buf[1];
}

void lora_write_reg(uint8_t reg, uint8_t value) {
    uint8_t buf[2];
    buf[0] = reg | 0x80; // escrita
    buf[1] = value;

    cs_select();
    spi_write_blocking(SPI_PORT, buf, 2);
    cs_deselect();
}

void lora_reset() {
    gpio_put(PIN_RST, 0);
    sleep_ms(10);
    gpio_put(PIN_RST, 1);
    sleep_ms(10);
}

bool lora_init() {
    uint8_t version = lora_read_reg(0x42);
    if (version != 0x12) {
        printf("Falha: versão incorreta do chip (0x%02X)\n", version);
        return false;
    }
    printf("SX1276 detectado! Versão: 0x%02X\n", version);

    // Sleep + LoRa
    lora_write_reg(0x01, 0x80);
    sleep_ms(10);

    // Frequência ~915 MHz
    lora_write_reg(0x06, 0xE4);
    lora_write_reg(0x07, 0xC0);
    lora_write_reg(0x08, 0x00);

    // Potência
    lora_write_reg(0x09, 0x8F);

    // FIFO base
    lora_write_reg(0x0E, 0x80); 
    lora_write_reg(0x0F, 0x00);

    // Modulação igual ao RX: BW=125kHz, CR=4/5, header explícito
    lora_write_reg(0x1D, 0x72);
    // SF7, CRC OFF
    lora_write_reg(0x1E, 0x74);
    // AGC auto
    lora_write_reg(0x26, 0x04);
    // SyncWord
    lora_write_reg(0x39, 0x34);

    printf("SX1276 inicializado com sucesso (SF7/BW125k, CRC OFF).\n");
    return true;
}

void lora_send(const char *data) {
    int i = 0;

    printf("Preparando envio: %s\n", data);

    // Ponteiro FIFO
    lora_write_reg(0x0D, 0x80);

    // Envia dados ao FIFO
    while (data[i] != '\0') {
        lora_write_reg(0x00, data[i]);
        i++;
    }

    // Define comprimento do payload
    lora_write_reg(0x22, i);

    // Inicia transmissão
    lora_write_reg(0x01, 0x83); // modo TX
    printf("Transmissão iniciada (%d bytes)...\n", i);

    // Espera até terminar (Polling do modo)
    while ((lora_read_reg(0x01) & 0x07) == 0x03) {
        sleep_ms(10);
    }

    printf("Transmissão finalizada!\n");
}

int main() {
    stdio_init_all();

    printf("Iniciando...\n");
    sleep_ms(3000); // tempo para abrir monitor serial

    // Configura SPI
    spi_init(SPI_PORT, 500 * 1000);
    gpio_set_function(PIN_SCK,  GPIO_FUNC_SPI);
    gpio_set_function(PIN_MOSI, GPIO_FUNC_SPI);
    gpio_set_function(PIN_MISO, GPIO_FUNC_SPI);

    // CS e RST
    gpio_init(PIN_CS);
    gpio_set_dir(PIN_CS, GPIO_OUT);
    gpio_put(PIN_CS, 1);

    gpio_init(PIN_RST);
    gpio_set_dir(PIN_RST, GPIO_OUT);
    gpio_put(PIN_RST, 1);

    // Reset do LoRa
    lora_reset();

    if (!lora_init()) {
        printf("Erro ao inicializar SX1276!\n");
        while (1) tight_loop_contents();
    }

    int contador = 0;
    while (1) {
        char msg[32];
        snprintf(msg, sizeof(msg), "Pacote %d", contador++);
        lora_send(msg);
        sleep_ms(2000);
    }
}
