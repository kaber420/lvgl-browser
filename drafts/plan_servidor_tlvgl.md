# Plan de Arquitectura: Servidor de Contenidos TLVGL

## Objetivo Principal
Construir un servidor completamente independiente al Proxy Web. Este servidor estará dedicado 100% a alojar y entregar **contenido propio** (creado por nosotros) en el nuevo formato **TLVGL** (TLV + LVGL) directamente al ESP32, evitando que tengas que escribir código binario o hexadecimal a mano.

---

## 1. El Servidor TLVGL (Integrado al Protocolo Mesh LoRa)
Será un proceso aislado (`tlvgl_server.py`), separado del Proxy Web.
- **Protocolo de Radio Custom (Capa 2/3):** En lugar de usar TCP/IP tradicional (que desperdicia 40+ bytes en cabeceras), el servidor se integrará con el protocolo de red Mesh diseñado para el chip SX1280 (descrito en `custom_mesh_protocol.md`). 
- **Cabeceras Optimizadas:** Soportará directamente las cabeceras locales de 9 bytes (para peticiones en la misma torre) y las globales de 21 bytes, ahorrando el máximo ancho de banda. 
- **Modo de Pruebas (TCP/WiFi):** Opcionalmente soportará un puente TCP/UDP puro como fallback para quienes estén desarrollando o probando localmente.
- **Flujo:** Cuando el ESP32 pida tu página por LoRa/2.4GHz, el paquete Mesh llegará al concentrador, el Servidor TLVGL leerá el archivo `.tlvgl` del disco y despachará los fragmentos de vuelta usando el tipo de control y el UUID de 4 bytes del cliente, sin cuellos de botella de red.
- **Ventaja:** Velocidad instantánea. No hay navegadores, no hay Selenium, no hay internet externo. Puros bytes al microcontrolador.

---

## 2. El Compilador y Asistente (HTML -> TLVGL)
Para evitar la pesadilla de escribir TLVGL hexadecimal a mano, construiremos un "Compilador" (`tlvgl_compiler.py`).
Tú escribirás interfaces usando **HTML y CSS normal** (Flexbox, grids, colores, etc).

El Compilador tomará ese HTML y hará lo siguiente:
1. **Renderizado de Cajas:** Mapea el HTML a nuestra resolución estricta del ESP32 (Ej. 320x480).
2. **Asistencia y Corrección (Linting):** 
   - Revisará que nada se salga de los límites.
   - *Ejemplo de ayuda:* "⚠️ Error: El botón 'Aceptar' (X=330) está fuera de la pantalla de 320px de ancho."
   - *Ejemplo de ayuda:* "⚠️ Advertencia: Texto truncado porque la caja es muy pequeña."
3. **Generación TLVGL:** Si todo es correcto matemáticamente, escupe el archivo `.tlvgl` puro y limpio.

---

## 3. Flujo de Trabajo de Desarrollo (Workflow)
1. Escribes tu interfaz en HTML normal.
2. Corres en la consola: `python tlvgl_compiler.py index.html`.
3. El compilador te asiste. Si te equivocas de tamaño, te avisa. Si todo está bien, genera `index.tlvgl`.
4. El ESP32 se conecta al puerto del Servidor TLVGL y dibuja la interfaz perfecta de forma instantánea.

---

## 4. Modulación Física y Seguridad Criptográfica (Hardware Accelerated)
Para asegurar el sistema sobre el aire (OTA) aprovechando al máximo el hardware del ESP32:

- **Modulación (FLRC):** Uso de la modulación **FLRC** del SX1280 (2.4GHz). Ofrece velocidades de hasta 1.3 Mbps con bajísima latencia, permitiendo que la interfaz gráfica llegue casi instantáneamente.
- **Protocolo de Seguridad (Handshake y Aceleración por Hardware):**
  1. **Provisionamiento (CA Root):** Al flashear el ESP32, se le inyecta la llave pública (CA) del Gateway Genuino.
  2. **Handshake (ECQV + ECDH):** Cuando el ESP32 se conecta, el Gateway envía su certificado ECQV. El ESP32 usa la CA que tiene guardada para verificar matemáticamente que **sí es el Gateway legítimo**. Acto seguido, acuerdan una llave de sesión (ECDH) con una vigencia de tiempo configurada.
  3. **Aceleración por Hardware (AES-GCM):** Una vez acordada la llave de sesión, toda la criptografía asimétrica pesada se apaga. El tráfico de la interfaz gráfica se cifra puramente con **AES-GCM**, aprovechando que el chip del ESP32 tiene un coprocesador criptográfico por hardware para AES. Esto significa que descifrar la interfaz no consume apenas CPU ni batería, manteniendo la fluidez de LVGL al máximo.
