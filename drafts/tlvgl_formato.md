# TLVGL — Formato Agnóstico al Transporte

**TLVGL es un formato de payload binario para interfaces LVGL.
No define ni depende de ningún medio de transporte.**

Los bytes que produce el compilador pueden viajar por cualquier canal físico o protocolo de red.
El receptor (ESP32) los parsea y dibuja la interfaz — sin saber ni importarle cómo llegaron.

---

## Medios de transporte compatibles

| Medio | Ejemplos | Notas |
|---|---|---|
| **Radio 2.4GHz** | FLRC (SX1280), LoRa 2.4GHz, GFSK | FLRC ofrece hasta 1.3 Mbps con mínima latencia |
| **Radio sub-GHz** | LoRa raw (SX127x), MeshCore, Meshtastic | Largo alcance; MeshCore y Meshtastic son mesh sobre LoRa |
| **WiFi (sin router)** | ESP-NOW, ESP-NOW LR | Nativo en cualquier ESP32, sin hardware adicional |
| **WiFi (con IP)** | TCP, UDP | Modo habitual de desarrollo y pruebas |
| **Cable** | UART, SPI, I²C | Debug y prototipos |
| **Cualquier otro** | BLE, satélite, palomas | El payload son bytes planos, sin restricción |

---

## Por qué es agnóstico

El formato solo define la estructura del contenido:

```
[TYPE 1B] [LEN 2B] [payload...]
```

No incluye:
- Direcciones de red
- Control de errores
- Fragmentación
- Handshake de sesión

Todo eso lo resuelve el transporte elegido.
TLVGL solo describe **qué dibujar** — no **cómo llegar**.
