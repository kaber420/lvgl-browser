# Motores de Scripting para PseudoNavegador (LVGL)

Este documento detalla la arquitectura "Políglota" propuesta para el proyecto `pseudohtml`, la cual permite interpretar múltiples lenguajes de scripting directamente en el ESP32 sin agotar la memoria.

## El Concepto: Carga Dinámica (Lazy Loading)
Dado que el ESP32-S3 cuenta con suficiente memoria Flash (8MB a 16MB) pero RAM limitada, los motores de los lenguajes se compilan e incrustan en el firmware de la memoria Flash (donde "duermen" sin gastar RAM).
El parseador en C++ del pseudo-navegador detecta la etiqueta `<script type="...">` y únicamente en ese momento carga en la PSRAM (RAM externa) el motor solicitado.

---

## Opciones de Motores Disponibles

### 1. JerryScript (JavaScript Real para IoT)
JerryScript es el motor de JavaScript desarrollado originalmente por Samsung, diseñado específicamente para microcontroladores con recursos extremadamente limitados.

*   **Lenguaje:** JavaScript (ECMAScript 5.1).
*   **Espacio en Flash (Tamaño del binario):** Aprox. **160 KB a 200 KB** (muy ligero).
*   **Consumo de RAM:** Puede funcionar establemente con menos de **64 KB** de RAM.
*   **Uso:** `<script type="text/javascript">`
*   **Ventaja:** Permite que los desarrolladores web tradicionales usen JS nativo para interactuar con LVGL.

### 2. MicroPython
El lenguaje más popular actualmente para hardware.
*   **Lenguaje:** Python 3.
*   **Espacio en Flash:** Aprox. **250 KB a 400 KB**.
*   **Consumo de RAM:** Requiere aprox. **30 KB a 50 KB** de base.
*   **Uso:** `<script type="text/micropython">`
*   **Ventaja:** Curva de aprendizaje cero para entusiastas de Raspberry Pi y Arduino modernos.

### 3. Wasm3 (WebAssembly)
El motor de ejecución de código binario compilado más rápido disponible para ESP32.
*   **Lenguaje:** Cualquiera que compile a WASM (Rust, C/C++, Go).
*   **Espacio en Flash:** Aprox. **60 KB a 100 KB** (El motor en sí es minúsculo).
*   **Consumo de RAM:** Muy dinámico, desde **10 KB** hacia arriba dependiendo de la app.
*   **Uso:** `<script type="application/wasm" src="app.wasm"></script>`
*   **Ventaja:** Seguridad estricta (Sandbox total) y velocidad de ejecución casi nativa, ideal para algoritmos matemáticos, compresión o criptografía pesada en el lado del cliente.

### 4. Lua
El estándar de facto de la industria de videojuegos y sistemas embebidos antiguos (ej. NodeMCU).
*   **Lenguaje:** Lua.
*   **Espacio en Flash:** Aprox. **100 KB**.
*   **Consumo de RAM:** Extremadamente bajo, arranca con **15 KB a 20 KB**.
*   **Uso:** `<script type="text/lua">`
*   **Ventaja:** Es el motor más fácil de vincular (bind) directamente con código C++ de LVGL.

---

## Interacción con LVGL (Bindings)
Independientemente del motor elegido, se desarrollará una API puente (Bindings). Cuando un script en JavaScript o Lua modifique el DOM (ej. `document.getElementById("btn").style.color = "red"`), el motor llamará internamente a las funciones nativas en C de `lv_obj_set_style_bg_color()` de LVGL para dibujar el cambio instantáneamente en pantalla.
