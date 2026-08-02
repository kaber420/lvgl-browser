# Plan de Implementación: Soporte para la página de Space Jam (1996) en LVGL

## Viabilidad
**¿Es viable?** Sí, es viable, pero requiere modificaciones sustanciales al motor de renderizado y parseo HTML actual del proyecto. El parseo de HTML actual es lineal y no soporta contenedores de tabla ni atributos en la etiqueta `<body>`.

## Objetivos
Para renderizar correctamente la página original de Space Jam (`https://www.spacejam.com/1996/`), necesitamos agregar soporte para:
1. **Fondo de Pantalla (`body background`)**: Extraer la imagen de fondo del `<body>` y usarla como fondo (en mosaico/tiled) en el contenedor principal de LVGL.
2. **Diseño en Tablas (`<table>`)**: La página original usa tablas para posicionar los planetas en un círculo alrededor del logo. Necesitamos que el parser soporte celdas y filas, y que el renderizador aplique posiciones absolutas o layouts de cuadrícula a estos elementos.

## Pasos Técnicos para `opencode`

### Paso 1: Modificar `html_parser.h` y `html_parser.cpp`
- **Etiqueta `<body>`**: En `handle_tag` y `handle_open`, agregar la detección de la etiqueta `body`. Extraer el atributo `background` y almacenarlo en la estructura `ParsedPage` (ej. `std::string body_bg_url;`).
- **Soporte para Tablas (`BLOCK_TABLE`, `BLOCK_TR`, `BLOCK_TD`)**:
  - En la enumeración `HtmlBlock::Type`, agregar `BLOCK_TABLE`, `BLOCK_TR`, `BLOCK_TD`, y `BLOCK_CENTER`.
  - En `handle_open` y `handle_close`, reconocer `table`, `tr`, `td`, y `center`.
  - Construir la jerarquía (anidamiento) correctamente en el árbol de `children`. Extraer atributos como `align`, `width` y `height` si están presentes.

### Paso 2: Modificar `browser.h` y `browser.cpp`
- **Renderizar el Fondo**:
  - En la clase `Browser`, al cargar una página (`render(const ParsedPage &page)`), verificar si `page.body_bg_url` tiene valor.
  - Si tiene valor, encolar la descarga de la imagen (usando `img_queue_`) igual que las imágenes normales, pero marcarla como imagen de fondo.
  - Una vez decodificada, aplicar la imagen al fondo de `content_` usando:
    ```c
    lv_obj_set_style_bg_img_src(content_, img_resource->data, 0);
    lv_obj_set_style_bg_img_tiled(content_, true, 0);
    ```
- **Renderizar Tablas**:
  - En la función `render_block`, delegar a `render_table(const HtmlBlock &b, lv_obj_t *parent)`.
  - Para representar las tablas, se puede usar `lv_obj_set_layout(parent, LV_LAYOUT_GRID)` en el contenedor de la tabla, y asignar cada `td` a una celda de la cuadrícula, o usar `LV_LAYOUT_FLEX` anidado (Flex de filas y Flex de columnas).
  - Como la página de Space Jam usa `<center>` y anidamientos simples para acomodar las cosas en el medio de los `<td>`, asegurar que las alineaciones (LV_FLEX_ALIGN_CENTER) se apliquen a los contenedores correspondientes.

### Paso 3: Asegurar Soporte GIF en LVGL
- La configuración de `lv_conf.h` (y CMakeLists.txt o platformio.ini) debe tener `LV_USE_GIF 1` para reproducir los GIFs animados correctamente. (Dado que ya funciona para las etiquetas `<img>`, esto solo requiere aplicar el mismo decodificador a los fondos).

## Instrucciones para opencode
Usar este documento para modificar el código fuente del navegador web e implementar la lógica de parsing de tablas y atributos de background en `html_parser` y `browser`.
