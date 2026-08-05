# Plan de Arquitectura: Servidor Nativo TLV

## Objetivo Principal
Construir un servidor completamente independiente al Proxy Web. Este servidor estará dedicado 100% a alojar y entregar **contenido propio** (creado por nosotros) en formato TLV directamente al ESP32, evitando que tengas que escribir código binario o hexadecimal a mano.

---

## 1. El Servidor Nativo (TCP)
Será un proceso aislado (`server_nativo.py`) corriendo en su propio puerto (ej. `8081`), separado del Proxy Web.
- **Flujo:** Cuando el ESP32 pida `/menu`, el servidor simplemente buscará el archivo `/public/menu.tlv` precompilado en el disco duro y enviará los bytes crudos por la red.
- **Ventaja:** Velocidad instantánea. No hay navegadores, no hay Selenium, no hay internet externo. Puros bytes al microcontrolador.

---

## 2. El Compilador y Asistente (HTML -> TLV)
Para evitar la pesadilla de escribir TLV hexadecimal a mano, construiremos un "Compilador" (`compiler.py`).
Tú escribirás interfaces usando **HTML y CSS normal** (Flexbox, grids, colores, etc).

El Compilador tomará ese HTML y hará lo siguiente:
1. **Renderizado de Cajas:** Mapea el HTML a nuestra resolución estricta del ESP32 (Ej. 320x480).
2. **Asistencia y Corrección (Linting):** 
   - Revisará que nada se salga de los límites.
   - *Ejemplo de ayuda:* "⚠️ Error: El botón 'Aceptar' (X=330) está fuera de la pantalla de 320px de ancho."
   - *Ejemplo de ayuda:* "⚠️ Advertencia: Texto truncado porque la caja es muy pequeña."
3. **Generación TLV:** Si todo es correcto matemáticamente, escupe el archivo `.tlv` puro y limpio.

---

## 3. Flujo de Trabajo de Desarrollo (Workflow)
1. Escribes tu interfaz en `drafts/paginas/index.html`.
2. Corres en la consola: `python compiler.py index.html`.
3. El compilador te asiste. Si te equivocas de tamaño, te avisa. Si todo está bien, genera `index.tlv`.
4. Mueves `index.tlv` a la carpeta del Servidor Nativo.
5. El ESP32 se conecta al puerto del Servidor Nativo y dibuja la interfaz perfecta de forma instantánea.

---

> **Notas de Edición:**
> (Puedes editar este documento como prefieras para añadir reglas, cambiar el puerto que deseas, o agregar ideas sobre las reglas de corrección que quieres que tenga el asistente).
