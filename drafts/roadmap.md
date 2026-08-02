# Roadmap: Navegador Retro ESP32

Visión general del desarrollo del navegador web retro para ESP32-S3/P4.
Cada fase es independiente y funcional por si sola.

---

## Estado actual

- **Firmware funcional**: navegador con barra de direcciones, back/forward/reload,
  historial, fetcher HTTP en background.
- **Parser HTML**: texto, headings, enlaces, `<marquee>`, `<hr>`, `<img>`, listas,
  tablas (solo estructura, sin layout).
- **Divs y columnas** (implementado): `<div bgcolor="...">` con auto-detección de
  columnas (2 hijos div → flex row 50/50).
- **SD**: carga de páginas locales y configuración WiFi desde microSD.
- **Pantalla**: 320x480, touch I2C, LVGL con scroll vertical.

---

## Fase 1: CSS `style` simplificado (HTML 4.01 Transitional)

**Archivo**: `drafts/plan-html401-css.md`
**Depende de**: Fase 0 (divs ya implementados)
**Estado**: Diseño completado, pendiente de implementar

### Resumen

Parser de `style="propiedad:valor"` en cualquier tag. Propiedades soportadas:

| Propiedad | Ejemplo | Mapeo LVGL |
|-----------|---------|------------|
| `color` | `color:#FFF` | text_color |
| `background-color` | `background-color:#000080` | bg_color |
| `width` | `width:30%` | lv_pct(30) |
| `font-size` | `font-size:24px` | selección de fuente |
| `text-align` | `text-align:center` | LV_TEXT_ALIGN_CENTER |
| `padding` | `padding:8px` | pad_all |
| `margin` | `margin:4px` | margin |
| `border` | `border:1px solid #000` | border_width + border_color |
| `display` | `display:none` | LV_OBJ_FLAG_HIDDEN |

### Cambios

1. `html_parser.h`: struct `CssStyle`, campo `css` en `HtmlBlock`
2. `html_parser.cpp`: `parse_style()`, integración en `handle_open`
3. `browser.cpp`: `render_div()` usa `CssStyle`, herencia de `color`
4. Fallback: `bgcolor`, `<font color>`, `<center>` siguen funcionando

---

## Fase 2: HTTPS/TLS

**Archivo**: `drafts/plan-https-tls.md`
**Depende de**: Fase 0 (ya funciona HTTP)
**Estado**: Diseño completado, pendiente de implementar

### Resumen

ESP32-S3 tiene aceleración de hardware para criptografía (AES, SHA, RSA, ECC).
`WiFiClientSecure` viene incluido en el core de Arduino ESP32 (usa mbedTLS).

### Cambios clave

1. `parse_url()`: aceptar `https://`, puerto 443 por defecto
2. `http_get()`: template con `WiFiClient`/`WiFiClientSecure`
3. `config.h`: opción `SSL_MODE` (insecure/fingerprint/CA cert)
4. `HttpFetcher`: task stack de 12KB → 20KB para TLS handshake

### Modos SSL

| Modo | Método | Seguridad | RAM extra |
|------|--------|-----------|-----------|
| Insecure | `setInsecure()` | Cifrado, sin verificación | ~20KB handshake |
| Fingerprint | `setFingerprint()` | Verifica hash del cert | ~20KB |
| CA Cert | `setCACert()` | Verificación completa | ~20KB + cert |

### Notas

- TLS handshake dura ~2-5s con aceleración de hardware
- La UI sigue respondiendo (fetcher en background task)
- PSRAM absorbe los buffers de TLS sin problema
- La mayoría de sitios modernos requieren HTTPS

---

## Fase 3: Layout via tablas (HTML 3.2 auténtico)

**Estado**: No iniciado
**Depende de**: Opcional, puede coexistir con Fase 1

### Resumen

Soporte para `<table>`, `<tr>`, `<td width="...">` como método de layout
auténtico de los años 90.

### Cambios

1. `html_parser.cpp`: `<table>` abre contenedor, `<tr>` crea fila,
   `<td width="30%">` crea columna con ancho
2. `browser.cpp`: `render_tabla()` con flex row por fila
3. Auto-detección: si `<table>` tiene `<tr>` con `<td width>`, usar columnas

---

## Fase 4: Fuentes y texto

**Estado**: No iniciado

### Resumen

- `<font size="...">` → mapear a montserrat 14/16/24
- Bold e italic ya funcionan con `<b>`, `<i>`
- Soporte para `font-family` básico (sans-serif, serif, monospace)

### Limitación

Solo 3 fuentes montserrat disponibles (14, 16, 24). No se pueden cargar
fuentes externas en tiempo de ejecución sin soporte de filesystem de fuentes.

---

## Fase 5: Imágenes

**Estado**: No iniciado

### Resumen

Las imágenes actualmente solo muestran `[IMG] alt text`. Implementar:
- Decodificación JPEG/GIF desde la SD
- Decodificación desde red (wget simple)
- Renderizado en LVGL con `lv_image`

### Limitaciones

- JPEG: libjpeg-tiny ya disponible en ESP32
- GIF: decodificador básico (frame único, sin animación)
- PNG: libpng pesada, alternativa: decodificador simplificado
- Memoria: imagen 320x480 RGB565 = 300KB, necesita PSRAM

---

## Fase 6: Formularios

**Estado**: No iniciado

### Resumen

- `<form>`, `<input>`, `<button>`, `<select>`
- Teclado virtual en pantalla para input de texto
- GET/POST de formularios

### Limitaciones

- Sin JavaScript, los formularios son limitados
- Solo GET (append de parámetros a URL) y POST básico

---

## Fase 7 (Opcional): lws LHP - Parser HTML5 + CSS completo

**Estado**: Idea futura, no iniciado
**Referencia**: [libwebsockets LHP](https://libwebsockets.org/git/libwebsockets/tree/READMEs/README.html-parser.md)

### Resumen

libwebsockets tiene un parser HTML5 + CSS que funciona en ESP32 con solo
200KB de heap. Parsea HTML5 y CSS inline en DOM, luego en Display List
Objects (DLOs) para renderizado línea por línea.

### Capabilidades de lws LHP

| Feature | Estado |
|---------|--------|
| HTML5 parser estándar | Funcionando (pre-alpha) |
| CSS inline | Funcionando |
| DIVs, text wrap, margin, padding | Funcionando |
| Font color, weight via CSS | Funcionando |
| JPEG, PNG (streaming) | Funcionando |
| Fuentes antialiased múltiples | Funcionando |
| HTTP/2 con multiplexing | Funcionando |
| TLS con JIT_TRUST (CA dinámico) | Funcionando |
| Renderizado línea por línea (SPI) | Funcionando |
| Fixed-point (sin FPU) | Funcionando |

### Restricciones

- HTML correcto requerido (no tolera malformaciones)
- CSS debe ser inline (no `<link>` a archivos externos)
- Sin soporte de `style=` attributes antiguos
- Sin JavaScript
- Sin rotación/animación CSS
- Sin escalado de imágenes
- Pre-alpha, búsqueda de colaboradores

### Comparación con nuestro browser

| Feature | Nuestro browser | lws LHP |
|---------|-----------------|---------|
| Parser HTML | Custom, tolerante | HTML5 estándar, estricto |
| CSS | bgcolor + style (planificado) | CSS inline |
| Layout | Flex row/column | Block layout con text wrap |
| Fonts | montserrat 14/16/24 | Múltiples antialiased |
| Imágenes | Placeholder texto | JPEG, PNG |
| Display | LVGL | Rasterizer línea por línea |
| TLS | WiFiClientSecure | lws TLS con JIT_TRUST |
| HTTP | HTTP/1.1 | HTTP/2 multiplexado |

### Opciones de integración

1. **Reemplazar parser**: usar lws LHP en vez de nuestro parser custom.
   Más estándar, pero perdemos tolerancia a HTML malformado y LVGL.

2. **Parser híbrido**: parsear con lws, renderizar con LVGL.
   Mantenemos la UI retro pero con parsing más estándar.

3. **Versión separada**: un "lws browser" como alternativa al
   "retro browser". Dos firmwares distintos.

### Cuándo considerar esto

- Cuando el parser custom no sea suficiente para sitios reales
- Si se quiere soporte real de CSS (no solo `style` simplificado)
- Cuando lws LHP salga de pre-alpha y sea más estable
- Si se quiere HTTP/2 con multiplexing de assets

---

## Nuevas Ideas y Propuestas de Usabilidad

### 1. Botón de Rotación de Pantalla (Modo Horizontal / Vertical)
* **Objetivo:** Permitir al usuario alternar entre orientación Vertical (Retrato - 320x480) y Horizontal (Apaisado - 480x320) con un botón físico o en pantalla.
* **Por qué es útil:** El modo horizontal ofrece un aspecto mucho más cercano a los monitores de escritorio de los 90s, ideal para ver tablas y columnas correctamente sin que se compriman demasiado lateralmente.
* **Implementación:**
  - Agregar un botón "Girar" en la barra de control del navegador en `src/browser.cpp`.
  - Usar la función de LVGL `lv_disp_set_rotation(NULL, LV_DISP_ROT_90)` (o `LV_DISP_ROT_270` / `LV_DISP_ROT_NONE`) para rotar el framebuffer.
  - Reajustar dinámicamente las dimensiones de `content_` y los paneles de cabecera/pie de la interfaz del navegador al alternar la rotación.

### 2. Solución al Bloqueo de Scroll (Scroll Bubbling) (¡Implementado!)
* **El Problema:** Al anidar múltiples contenedores `<div>` dentro de la página, LVGL asigna la bandera `LV_OBJ_FLAG_SCROLLABLE` por defecto a cada caja nueva. Cuando el usuario intentaba arrastrar la página para hacer scroll, el gesto de arrastre era "capturado" por la caja `div` más profunda (que no tiene scroll ya que todo su contenido cabe dentro), impidiendo que el gesto subiera al contenedor de la página principal (`content_`).
* **La Solución:** Limpiar explícitamente la bandera de scroll (`lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE)`) en todas las cajas `div` y columnas creadas. Esto permite que los gestos táctiles "burbujeen" hacia arriba libremente, restaurando el scroll vertical fluido en toda la página.

### 3. Fase 3 Ampliada: Soporte de Tablas (HTML Tables)
* **Objetivo:** Para páginas retro de datos (como tablas de clima, cotizaciones o noticias), es crucial interpretar `<table>`, `<tr>` y `<td>`.
* **Diseño:**
  - El parser generará bloques de tipo `BLOCK_TABLE` que contendrán filas y columnas.
  - El renderizador mapeará cada fila a un flex container horizontal (`LV_FLEX_FLOW_ROW`) y cada celda (`<td>`) a una columna interna proporcional al atributo `width="..."` o dividida equitativamente, logrando un formateo nativo y preciso.

---

## Orden de implementación recomendado

```
Fase 0: Divs y columnas        [HECHO]
  │
Fase 1: CSS style simplificado  [DISEÑO COMPLETADO]
  │
  ├── Fase 2: HTTPS/TLS         [HECHO]
  │
  ├── Fase 3: Tablas            [NO INICIADO]
  │
  ├── Fase 4: Fuentes           [NO INICIADO]
  │
  ├── Fase 5: Imágenes          [NO INICIADO]
  │
  └── Fase 6: Formularios       [NO INICIADO]

  ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─

  Fase 7: lws LHP (opcional)    [NO INICIADO]
```

Las fases 2-6 son independientes entre sí y pueden implementarse en cualquier orden después de la Fase 1.

---

## Notas generales

- **Estándar**: HTML 4.01 Transitional como baseline. No Frankenstein.
- **Estilo**: Atributos deprecated soportados como fallback (`bgcolor`, `<font>`, `<center>`). `style` tiene prioridad.
- **Memoria**: ESP32-S3 con PSRAM (8MB) da holgura para todo.
- **P4**: Más RAM y CPU, pero LVGL y las limitaciones del parser son las mismas.
- **Sin JavaScript**: el navegador es solo HTML/CSS estático.
- **Coherencia retro**: todo lo que se implemente debe ser coherente con el espíritu de los 90s. No implementar features modernas.
- **lws LHP**: alternativa futura para un parser HTML5/CSS más estándar. No reemplaza el browser retro, es una opción para una versión más capaz.
- **Proxy Transcodificador SBC**: Solución alternativa/híbrida para renderizar páginas modernas complejas de forma rápida, delegando el peso del DOM y HTTPS/TLS en un proxy local del SBC (ver [sbc_proxy_design.md](file:///home/kaber420/Documentos/proyectos/lvgl-test/drafts/sbc_proxy_design.md)).


