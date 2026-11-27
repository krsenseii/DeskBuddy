# Desk Buddy - ESP-IDF 6.1 / ESP32-C3 Super Mini

Proyecto nativo en C para probar la OLED SH1106 SPI de 128x64 y el sensor táctil TTP223.
No utiliza Arduino ni librerías externas: implementa una inicialización SH1106 sencilla y un framebuffer monocromo usando el driver SPI de ESP-IDF.

## Conexiones (usar las etiquetas GPIO impresas en la placa)

### OLED SH1106 SPI

| OLED | ESP32-C3 Super Mini |
|---|---|
| GND | GND |
| VCC | 3V3 |
| CLK / SCK | GPIO4 |
| MOSI / DIN | GPIO6 |
| CS | GPIO7 |
| DC / A0 | GPIO3 |
| RES / RST | GPIO1 |

### TTP223

| TTP223 | ESP32-C3 Super Mini |
|---|---|
| VCC | 3V3 |
| GND | GND |
| OUT / SIG | GPIO10 |

OLED y TTP223 deben compartir GND. Alimentación de ambos módulos a 3,3 V para esta prueba. No conectes 5 V a ningún GPIO.

**Importante:** las conexiones se identifican por el número GPIO impreso en la placa, no por el número de posición física. Los clones de ESP32-C3 Super Mini pueden tener serigrafías/disposiciones distintas. Comprueba cada etiqueta antes de conectar o soldar.

## Qué hace el programa

- Dibuja dos ojos robóticos rectangulares en la OLED.
- Hace un parpadeo corto cada 3,8 segundos.
- Al tocar el TTP223, agranda las pupilas y cambia a expresión de sorpresa.
- Escribe en el monitor serie cada detección y liberación del toque.

La salida del TTP223 se supone activa en HIGH. Si tu módulo está configurado en activo LOW, cambia `TOUCH_ACTIVE_LEVEL` de `1` a `0` en `main/main.c`.

## Compilar y cargar

Abrir una terminal ESP-IDF 6.1 y situarse en la carpeta del proyecto:

```bash
idf.py set-target esp32c3
idf.py build
idf.py -p COMx flash monitor
```

Sustituye `COMx` por el puerto serie correspondiente. Si ya se configuró el target ESP32-C3 anteriormente, no es necesario repetir `set-target`.

## Ajustes si la pantalla no se ve correctamente

- Si la imagen aparece desplazada horizontalmente, modifica `OLED_X_OFFSET` de `2` a `0` (o ajusta de 0 a 2).
- Si la pantalla no responde, revisa que el módulo sea SPI y que el orden CLK/MOSI/CS/DC/RES coincida con las etiquetas de su conector.
- Si la pantalla funciona pero el toque no se detecta, revisa el OUT del TTP223, la masa común y `TOUCH_ACTIVE_LEVEL`.

## Limitaciones

El código está preparado para SH1106 128x64 en interfaz SPI de cuatro hilos. No es para el antiguo OLED SSD1306 I2C de 0,91 pulgadas. El programa no gestiona Wi-Fi, Bluetooth, batería ni apagado de bajo consumo.
