# Optimización Gráfica: Doble Buffering y DMA en LVGL

Este documento sirve como referencia técnica para solucionar los problemas de bajo rendimiento (bajos FPS) y bloqueos de CPU en proyectos basados en ESP32 con LVGL (como `pseudohtml` y `tablehub`).

## 1. El Problema Actual (Un solo Buffer en PSRAM)

Actualmente, la inicialización de la pantalla se está haciendo reservando un único buffer del tamaño total de la pantalla en la **PSRAM** (Memoria RAM externa).

**Código problemático común:**
```cpp
uint32_t buf_size = 320 * 480 * 2; // Pantalla completa
uint8_t *buf = (uint8_t *)ps_malloc(buf_size); // Usando PSRAM lenta
lv_display_set_buffers(disp, buf, NULL, buf_size, LV_DISPLAY_RENDER_MODE_FULL);
```

**Consecuencias:**
1. **Sin DMA Real:** El hardware del ESP32 tiene limitaciones para transferir datos de la PSRAM externa directamente a la pantalla (SPI/RGB) usando DMA (Direct Memory Access).
2. **Cuello de botella en la CPU:** Como el DMA no actúa, el procesador (CPU) tiene que copiar píxel por píxel hacia la pantalla mediante `bus->writePixels()`. Durante este tiempo, la CPU se congela y no puede procesar toques en la pantalla, sensores, WiFi ni scripts (WASM/Lua).
3. **Falta de Doble Buffering:** Al tener un solo buffer (`NULL` en el segundo parámetro), LVGL debe esperar a que el dibujo en pantalla termine completamente antes de poder empezar a calcular el siguiente cuadro (frame).

---

## 2. La Solución: Doble Buffer en SRAM Interna (El Ping-Pong)

Para desatar el verdadero poder gráfico del ESP32-S3 y llegar a 60 FPS fluidos, se debe cambiar la estrategia a **Doble Buffering con DMA**.

En lugar de un buffer gigante en PSRAM, se piden **dos buffers pequeños** (usualmente 1/10 del tamaño de la pantalla) obligatoriamente en la **SRAM Interna**, la cual está conectada directamente al motor de DMA del chip.

**Código Optimizado:**
```cpp
// 1. Calculamos 1/10 del tamaño total de la pantalla en píxeles (x2 por RGB565)
uint32_t buf_size = (320 * 480 * 2) / 10; 

// 2. Obligamos al ESP32 a darnos memoria de la SRAM interna apta para DMA
uint8_t *buf1 = (uint8_t *)heap_caps_malloc(buf_size, MALLOC_CAP_DMA);
uint8_t *buf2 = (uint8_t *)heap_caps_malloc(buf_size, MALLOC_CAP_DMA);

if (buf1 && buf2) {
    // 3. Asignamos AMBOS buffers a LVGL en modo PARTIAL
    lv_display_set_buffers(disp, buf1, buf2, buf_size, LV_DISPLAY_RENDER_MODE_PARTIAL);
    Serial.println("Doble Buffering con DMA inicializado correctamente.");
} else {
    Serial.println("Error: No hay suficiente SRAM interna para el DMA.");
}
```

### ¿Cómo funciona la magia del Ping-Pong?
1. LVGL dibuja la primera parte de la interfaz en el **Buffer 1**.
2. Cuando termina, le dice a la pantalla (vía `my_disp_flush`) que mande el **Buffer 1**. 
3. El hardware de DMA se encarga de enviarlo silenciosamente en segundo plano.
4. **¡MÁS IMPORTANTE!** Mientras el DMA envía el Buffer 1, el procesador del ESP32 NO se detiene. Inmediatamente empieza a dibujar la siguiente parte de la interfaz en el **Buffer 2**.
5. Cuando el DMA termina con el 1, toma el 2, y LVGL vuelve al 1.

### Resultados de la Optimización
- **FPS Duplicados o Triplicados:** Al trabajar en paralelo (CPU dibujando + DMA transfiriendo), los cuadros por segundo suben drásticamente.
- **Sin Efecto de Barrido (Tearing):** Las animaciones y el scroll se vuelven completamente fluidos.
- **CPU Libre:** Ahora el ESP32 tiene tiempo libre para ejecutar la lógica de Wasm3, leer sensores, o procesar paquetes LoRa sin que la pantalla se congele.

*Aplicar este cambio es el primer paso obligatorio en proyectos gráficos serios como `pseudohtml` y `tablehub` antes de empezar a inyectarles procesamiento pesado.*
