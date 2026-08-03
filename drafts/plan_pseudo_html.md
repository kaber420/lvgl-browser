# Plan de Implementación: Motor "Pseudo-HTML" con Layouts de LVGL

Este documento detalla el enfoque arquitectónico para transformar el analizador y renderizador actual en un motor de "Pseudo-HTML". El objetivo es permitir a los usuarios crear interfaces usando sintaxis web estándar (`<table>`, `<div>`, etc.), pero procesando estas etiquetas directamente como configuraciones de Layout (Flexbox) nativas de LVGL.

## 1. Creación de copia de seguridad (Borrador / Proyecto alterno)
Antes de modificar el motor principal, crearemos una copia completa de la carpeta del proyecto actual (`lvgl-test-github`). Esto nos permitirá desarrollar esta "revisión propia" sin romper el navegador original que ya funciona con la web retro.
- Copiaremos el proyecto a una nueva carpeta llamada `lvgl-pseudo-html` o similar.

## 2. Modificación del Analizador HTML (Parser)
El analizador (HTMLParser) ya soporta jerarquías anidadas básicas a través del vector `children`. Necesitaremos reforzar esta lógica para las tablas en `html_parser.cpp`:
- Asegurar que al encontrar `<table ...>`, se llame a `open_container(BLOCK_TABLE)`.
- Manejar `<tr>` haciendo `open_container(BLOCK_TR)`.
- Manejar `<td>` haciendo `open_container(BLOCK_TD)`.
- Parsear y almacenar correctamente los atributos de tamaño `width="X%"` o `width="Xpx"` en la estructura `HtmlBlock`.

## 3. Modificación del Motor de Renderizado (Browser)
Aquí se mapearán las etiquetas a Flexbox en `browser.cpp`:
- Modificar la función `render_page()` para procesar recursivamente los `children`.
- **`<table>`**: Crear `lv_obj_create` con layout `LV_LAYOUT_FLEX` y dirección `LV_FLEX_FLOW_COLUMN` (Las filas se apilan hacia abajo).
- **`<tr>` (Fila)**: Crear `lv_obj_create` con layout `LV_LAYOUT_FLEX` y dirección `LV_FLEX_FLOW_ROW` (Las celdas se apilan una al lado de la otra).
- **`<td>` (Celda)**: Crear `lv_obj_create`. Si no tiene un ancho fijo, usar `lv_obj_set_flex_grow(obj, 1)` para que las celdas se repartan equitativamente el espacio.
- **`<div>`**: Mapearlo también a un contenedor Flexbox (probablemente en columna por defecto).

## 4. Pruebas
1. Copiar el directorio del proyecto y compilar el nuevo `lvgl-pseudo-html`.
2. Crear un archivo `test.html` con una estructura de tabla compleja.
3. Verificar la correcta distribución del espacio en pantalla usando Flexbox de LVGL.
