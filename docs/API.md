# API local del Desk Buddy

HTTP en la LAN, puerto 80, JSON UTF-8. Anuncio mDNS `_deskbuddy._tcp` con TXT
`name`, `id` (= hostname `deskbuddy-xxxx`) y `fw`.

## Emparejamiento

| Paso | Petición | Respuesta |
|------|----------|-----------|
| 1 | `POST /api/pair {}` | El robot muestra un PIN de 6 cifras durante 120 s. Responde `{ok, expires_in}` |
| 2 | `POST /api/pair {"pin":"123456"}` | `{ok, token}` |

Todo lo demás (salvo `GET /api/info`) exige la cabecera `Authorization: Bearer <token>`.

Errores: `{ok:false, error}`:

| Código | `error` |
|--------|---------|
| 401 | `not_paired` |
| 403 | `wrong_pin` |
| 410 | `pin_expired` |
| 429 | `too_many_attempts` |
| 400 | `bad_json`, `bad_action`, `bad_path`, `missing_text`, `missing_expression`… |
| 404 | `no_task` |

## Endpoints

| Método | Ruta | Cuerpo / notas |
|--------|------|----------------|
| GET | `/api/info` | `{name, id, fw, authorized}` (sin token) |
| POST | `/api/unpair` | Invalida el token |
| GET | `/api/state` | Ver más abajo |
| GET/PUT | `/api/settings` | PUT parcial; devuelve los ajustes completos |
| GET/POST | `/api/tasks` | POST crea y devuelve la tarea |
| GET/PUT/DELETE | `/api/tasks/{id}` | |
| POST | `/api/tasks/{id}/done` | Completa (las repetitivas pasan a la siguiente) |
| POST | `/api/tasks/{id}/snooze` | `{minutes}` |
| GET/POST | `/api/pomodoro` | `{action: start\|pause\|resume\|toggle\|stop\|skip\|next}` |
| POST/DELETE | `/api/message` | `{text ≤160, expression="love"}` |
| POST | `/api/expression` | `{expression, seconds}` |
| POST | `/api/time` | `{epoch, tz}`. La zona horaria (POSIX) se guarda si cambia |
| POST | `/api/identify` | El robot hace señas |
| POST | `/api/reboot` | |
| POST | `/api/wifi/forget` | |
| POST | `/api/factory_reset` | |

Expresiones: `neutral happy sad focused surprised sleepy asleep love wink suspicious curious excited`.

## Estado

```json
{
  "name": "Buddy",
  "fw": "1.0.0",
  "time": 1797800000,
  "time_valid": true,
  "uptime": 3600,
  "free_heap": 140000,
  "expression": "neutral",
  "screen": "eyes",
  "night": false,
  "message": null,
  "pending_tasks": 0,
  "wifi": {"ssid": "...", "ip": "...", "rssi": -60},
  "pomodoro": {
    "state": "idle|running|paused|waiting",
    "phase": "work|short_break|long_break",
    "remaining": 0,
    "total": 0,
    "done_in_cycle": 0,
    "every": 4,
    "stats": {"today": 0, "total": 0, "focus_minutes": 0, "week": [0, 0, 0, 0, 0, 0, 0]}
  },
  "weather": {"temp": 0, "tmax": 0, "tmin": 0, "code": 0, "desc": "", "rain_prob": 0, "updated": 0}
}
```

- `week[0]` es hoy.
- `weather` es `null` si está desactivado o aún no hay datos.

## Ajustes

```json
{
  "name": "Buddy",
  "pomodoro": {"work": 25, "short": 5, "long": 15, "every": 4, "auto_break": true, "auto_work": false},
  "display": {"brightness": 70, "flip": false, "card_timeout": 15, "show_seconds": false},
  "night": {"enabled": true, "start": 1380, "end": 450, "screen_off": false},
  "liveliness": 60,
  "weather": {"enabled": true, "lat": 40.4, "lon": -3.7, "city": "Madrid"},
  "tz": "CET-1CEST,M3.5.0,M10.5.0/3",
  "countdowns": [{"name": "Vacaciones", "date": "2027-01-15"}]
}
```

Límites:

| Campo | Rango |
|-------|-------|
| `pomodoro.work` | 1–120 |
| `pomodoro.short` | 1–60 |
| `pomodoro.long` | 1–90 |
| `pomodoro.every` | 1–12 |
| `display.brightness` | 0–100 |
| `display.card_timeout` | 3–120 s |
| `night.start` y `night.end` | minutos del día, 0–1439 |
| `liveliness` | 0–100 |
| `countdowns` | máximo 3 |
| `name` | 24 caracteres |
| `weather.city` | 32 caracteres |
| `tz` | 48 caracteres |

## Tarea

```json
{"id": 3, "title": "Regar", "type": "todo|once|daily|weekly", "date": "2026-12-24", "time": "19:00",
 "days": [1, 4], "done": false, "remind": true, "pending": false, "next": 1797876000}
```

- `todo` no lleva hora; el resto, sí.
- `date` solo en `once`.
- `days` solo en `weekly` (1 = lunes).
- `next` es la próxima vez que salta, en epoch, o `null`.

Texto: el robot dibuja ASCII más `áéíóúñüÑÁÉÍÓÚ¿¡°º·…♥→`. La app sustituye o quita lo demás.

## Robot falso para pruebas

`firmware/tools/mock_robot.py [puerto] [host]` imita esta API en memoria y escribe el PIN en la
consola.
