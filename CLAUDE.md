# SRAND: contexto del proyecto para Claude

SRAND es un compañero de escritorio que es un **regalo para la novia del autor**. Está hecho con un ESP32-C3, una pantalla OLED y un sensor táctil. Se controla desde una app Android por la WiFi de casa. Quien lo recibe no debe tener que tocar código nunca: todo se configura desde la app.

## Reglas

- **Idioma:** responde siempre en castellano (España). Los comentarios del código también van en castellano.
- **Nombre:** se llama **SRAND**. En cualquier texto que vea el usuario (app, pantalla, portal WiFi, guía), **no uses nunca la palabra "robot"**. Pon "SRAND" sin artículo: "a SRAND", "de SRAND", "SRAND te avisará". Los nombres internos del código (`deskbuddy`, `robotText`, `DeskBuddyApi`…) se quedan como están.
- **Carita:** solo tiene ojos. No añadas boca ni nariz.
- **Firmware:** ESP-IDF en C. **Nunca Arduino.**
- **Hardware:** no se puede añadir hardware nuevo. Cualquier función nueva tiene que salir por software.
- **Mensaje de bienvenida:** el texto de `app/app/src/main/res/values/strings.xml` (`welcome_title`, `welcome_text`, `welcome_button`) lo escribe el autor. No lo cambies sin que te lo pida.
- **Repo público:** no subas datos personales, contraseñas WiFi ni tokens.

## Hardware y pines

Placa ESP32-C3 Super Mini, pantalla OLED SH1106 SPI de 128×64 (7 pines) y sensor TTP223. Los pines están en `firmware/main/board.h`.

| Señal | GPIO |
|---|---|
| OLED CLK (D0) | 4 |
| OLED MOSI (D1/SDA) | 6 |
| OLED CS | 7 |
| OLED DC | 3 |
| OLED RES | 1 |
| TTP223 OUT (activo en alto) | 10 |

- Todo va alimentado a 3,3 V.
- No uses los GPIO 8 ni 9: intervienen en el arranque y el 8 lleva el LED de la placa.
- `OLED_SPI_HZ` está a 1 MHz porque el montaje lleva cables dupont.
- `OLED_SELFTEST` y `OLED_PINTEST` están en `board.h`. Ahora valen 0. Son pruebas de diagnóstico: un destello blanco al arrancar y poner cada pin en alto por turnos.
- Columna de offset del SH1106: 2 (`sh1106.c`).

### Qué se ha probado en el hardware real (diciembre 2026)

- La OLED funciona. El fallo inicial era de cableado.
- El TTP223 funciona, pero no atraviesa la carcasa impresa: 60×48×36 mm, pared de 2 mm de PLA. El autor lo resolvió con un apaño metálico que atraviesa la pared, cableado al pad del sensor. El autor no tiene impresora 3D.
- El portal WiFi arranca en unos 0,5 s. Al móvil le cuesta un rato ver la red nueva.
- Falta probar el flujo completo con el móvil real: portal, emparejado, tareas, pomodoro y mensajes.

## Estructura

| Carpeta | Qué contiene |
|---|---|
| `firmware/main/` | Firmware: `ui.c` (lógica de pantallas y gestos), `screens.c`, `eyes.c`, `api.c` (HTTP + mDNS), `wifi_mgr.c`, `portal.c`/`portal.html`, `tasks.c`, `pomodoro.c`, `weather.c`, `clock_mgr.c`, `settings.c`, `touch.c`, `sh1106.c`, `gfx.c`, `font5x7.c` |
| `firmware/sim/` | Simulador para PC que dibuja ojos y pantallas en PNG |
| `firmware/tools/mock_robot.py` | API falsa para probar la app sin hardware: `python firmware/tools/mock_robot.py 8080`. Escribe el PIN en la consola |
| `app/` | App Android en Kotlin + Jetpack Compose. Pantallas en `app/app/src/main/java/com/deskbuddy/app/ui/` |
| `docs/API.md` | API HTTP entre la app y SRAND |
| `docs/Guia_rapida.md` | Guía para la persona que recibe SRAND |

### API y funcionamiento

- HTTP en el puerto 80. SRAND se anuncia por mDNS como `_deskbuddy._tcp`.
- Emparejado con un PIN que aparece en la pantalla. Después, la app manda `Authorization: Bearer <token>`.
- Si SRAND no tiene WiFi configurada, crea la red `SRAND-XXXX` con portal cautivo y enseña un QR.
- Gestos del sensor:
  - Toques: 1, 2 o 3 seguidos, con una ventana de 420 ms.
  - Pulsación larga: 800 ms.
  - Antirrebote: 25 ms.
  - En el log aparece `gesto: N toque(s)`.

## Compilar

### Firmware

Requiere ESP-IDF **v6.1.1** (gcc 15, `-Werror`: no puede haber warnings). Consola por USB Serial JTAG.

```bash
cd firmware
idf.py build
idf.py -p <PUERTO> flash monitor
```

- En el PC del autor (Windows):
  - El IDF está en `D:\Espressif`.
  - Para flashear: `powershell -ExecutionPolicy Bypass -File firmware\flash.ps1 COM7`. Añade `borrar` al final para borrar también la NVS.
- En Linux o en la nube: instala ESP-IDF v6.1.1 y luego ejecuta `. $IDF_PATH/export.sh`.
- Desde la nube no se puede flashear. Después de cambiar el firmware, el autor flashea en su PC.

### App

- Usa AGP 9.5, Gradle 9.9 y JDK 21.
- `compileSdk` es 37.2 (`release(37) { minorApiLevel = 2 }`) y `minSdk` 26.

```bash
cd app
./gradlew assembleDebug      # APK en app/app/build/outputs/apk/debug/app-debug.apk
```

- Hace falta un `app/local.properties` con `sdk.dir=...`. No está en git.
- En el PC del autor, el SDK está en `D:\Android\Sdk` y Android Studio en `D:\Android\android-studio`.
- El APK no se sube al repo. El autor lo copia como `SRAND.apk` y se lo pasa al móvil.

## Pendiente / ideas

- Probar el flujo completo con el móvil real y corregir lo que salga.
- Si hace falta, ajustar los tiempos de los gestos en `firmware/main/touch.h`.
- Cuando haya cableado soldado, quizá subir `OLED_SPI_HZ` a 4 MHz.
