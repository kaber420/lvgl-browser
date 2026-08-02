# Plan: HTML 4.01 Transitional + CSS basico para el navegador retro ESP32

Objetivo: migrar del enfoque actual (atributos `bgcolor` en divs) a un parser
de CSS `style` simplificado, basado en HTML 4.01 Transitional. Esto da un
navegador estandar, no Frankenstein, que soporta layout de columnas via
`style="width:30%"` en divs y colores via `style="background-color:#000080"`.

## Referencia: HTML 4.01 Transitional (1999)

- Soporta `style` en cualquier elemento (valido, no es hack).
- Mantiene `<font>`, `<center>`, `<body bgcolor>` como deprecated.
- Tablas con `width` siguen funcionando.
- CSS1/CSS2 basico: `width`, `color`, `background-color`, `font-size`,
  `text-align`, `padding`, `margin`, `border`, `display`.

## Estado actual del codigo

- `html_parser.h:17`: `BLOCK_DIV` ya existe con `bg`, `has_bg`, `children`.
- `html_parser.cpp:52-62`: `parse_hex_color()` ya existe.
- `html_parser.cpp:114-131`: `commit()` ya inserta en `stack_` o `page_->blocks`.
- `html_parser.cpp:219-249`: `handle_open` crea divs con `bgcolor`.
- `browser.cpp:22-26`: `is_dark()` ya existe.
- `browser.cpp:519-573`: `render_div()` ya existe con auto-deteccion de columnas.
- El parser actual solo lee `bgcolor` como atributo directo. No parsea `style`.

## Diseno

### 1. Estructura CssStyle en html_parser.h

Nueva estructura para estilos parseados:

```cpp
struct CssStyle {
    uint32_t color = 0;          // color de texto (0 = no especificado)
    bool has_color = false;
    uint32_t bg_color = 0;       // background-color
    bool has_bg = false;
    uint8_t font_size = 0;       // 0 = no especificado, 14/16/24
    bool has_font_size = false;
    uint8_t width = 0;           // porcentaje 0-100 (0 = auto)
    bool has_width = false;
    uint8_t text_align = 0;      // 0=none, 1=left, 2=center, 3=right
    bool has_text_align = false;
    uint8_t padding = 0;         // px
    bool has_padding = false;
    uint8_t margin = 0;          // px
    bool has_margin = false;
    uint8_t border_width = 0;    // px
    bool has_border = false;
    uint32_t border_color = 0;
    bool hidden = false;         // display:none
};
```

Añadir a `HtmlBlock`:

```cpp
CssStyle css;  // estilos del atributo style="..."
```

### 2. Parser de CSS simplificado en html_parser.cpp

Funcion `parse_style(const std::string &s, CssStyle &out)`:

- Separar por `;` para obtener cada declaracion.
- Para cada declaracion, separar por `:` para obtener propiedad y valor.
- Trim de clave y valor.
- Switch sobre la propiedad:

```cpp
void parse_style(const std::string &s, CssStyle &out) {
    // Dividir por ';'
    // Para cada parte: dividir por ':'
    // key = trim(left), value = trim(right)
    if (key == "color")          out.color = parse_hex_color(value);
    else if (key == "background-color") out.bg_color = parse_hex_color(value);
    else if (key == "width")     out.width = parse_percent(value);
    else if (key == "font-size") out.font_size = parse_px(value);
    else if (key == "text-align") {
        if (value == "center") out.text_align = 2;
        else if (value == "right") out.text_align = 3;
        else out.text_align = 1;
    }
    else if (key == "padding")   out.padding = parse_px(value);
    else if (key == "margin")    out.margin = parse_px(value);
    else if (key == "border")    parse_border(value, out);
    else if (key == "display" && value == "none") out.hidden = true;
}
```

Helpers necesarios:

```cpp
static uint8_t parse_percent(const std::string &s) {
    // "30%" -> 30, "30" -> 30, "" -> 0
}

static uint8_t parse_px(const std::string &s) {
    // "8px" -> 8, "8" -> 8, "" -> 0
}

static void parse_border(const std::string &s, CssStyle &out) {
    // "1px solid #000" -> width=1, color=0x000000
    // Simplificado: solo detectar si contiene "px" y un color hex
}
```

### 3. Integracion en handle_open

En `handle_open`, para cualquier tag que pueda tener `style`:

```cpp
std::string style_str = attr(s, e, "style");
CssStyle css;
if (!style_str.empty()) parse_style(style_str, css);
```

Para `<div>` specifically, tambien leer `bgcolor` como fallback:

```cpp
if (n == "div" || ...) {
    // Si tiene style="background-color:..." usar eso
    // Si no, usar bgcolor="..." (deprecated pero soportado)
    if (!css.has_bg) {
        std::string bg_str = attr(s, e, "bgcolor");
        if (!bg_str.empty()) {
            css.bg_color = parse_hex_color(bg_str);
            css.has_bg = true;
        }
    }
    // Si tiene style="width:..." usar eso
    // Si no, usar width="..." (en td/th)
    if (!css.has_width && (n == "td" || n == "th")) {
        std::string w_str = attr(s, e, "width");
        if (!w_str.empty()) css.width = parse_percent(w_str);
    }
    div.css = css;
}
```

Para `<td>` y `<th>` (HTML 4.01): tambien leer `width` como atributo directo
(deprecated pero estandar en tablas).

### 4. Campos en HtmlBlock

```cpp
struct HtmlBlock {
    // ... campos existentes ...
    uint32_t bg = 0xFFFFFF;      // de bgcolor attr (legacy)
    bool has_bg = false;
    uint8_t width = 0;           // porcentaje (de width attr o style)
    bool has_width = false;
    CssStyle css;                // estilos del atributo style="..."
    std::vector<HtmlBlock> children;
};
```

### 5. Renderer: render_div con soporte CSS

En `browser.cpp`, `render_div()` actualiza para usar `css`:

```
render_div(b, parent):
  box = lv_obj_create(parent)
  lv_obj_set_width(box, lv_pct(100))
  lv_obj_set_style_border_width(box, 0, 0)
  lv_obj_set_style_radius(box, 0, 0)

  // Fondo: style.bg_color > bgcolor > transparent
  bg = b.css.has_bg ? b.css.bg_color : (b.has_bg ? b.bg : 0)
  has_bg = b.css.has_bg || b.has_bg
  if (has_bg):
    lv_obj_set_style_bg_color(box, lv_color_hex(bg), 0)
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0)
    lv_obj_set_style_pad_all(box, b.css.has_padding ? b.css.padding : 4, 0)

  // Padding
  if (b.css.has_padding)
    lv_obj_set_style_pad_all(box, b.css.padding, 0)

  // Border
  if (b.css.has_border)
    lv_obj_set_style_border_width(box, b.css.border_width, 0)
    lv_obj_set_style_border_color(box, lv_color_hex(b.css.border_color), 0)

  // Hidden
  if (b.css.hidden)
    lv_obj_add_flag(box, LV_OBJ_FLAG_HIDDEN)

  // Auto-deteccion de columnas
  bool is_cols = (b.children.size() >= 2 && all children are DIVs)

  if (is_cols):
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW)
    for (child in b.children):
      col = lv_obj_create(box)
      w = child.css.has_width ? child.css.width : (100 / b.children.size())
      lv_obj_set_width(col, lv_pct(w))
      render_div(child, col)
  else:
    // Render texto con estilos
    if (!b.text.empty()):
      label = lv_label_create(box)
      lv_label_set_text(label, b.text.text.c_str())
      // Color de texto: style.color > heredado del padre > negro
      text_color = b.css.has_color ? b.css.color : heredado
      lv_obj_set_style_text_color(label, lv_color_hex(text_color), 0)
      // Font size
      font = b.css.has_font_size ? font_por_size(b.css.font_size) : default
      lv_obj_set_style_text_font(label, font, 0)
      // Text align
      if (b.css.has_text_align)
        lv_obj_set_style_text_align(label, b.css.text_align, 0)
    for (child in b.children):
      render_div(child, box)
```

### 6. Herencia de estilos

Los colores de texto se heredan del padre. Si un div tiene
`style="color:#FFF"` y un hijo no tiene `color`, hereda el del padre.

Implementacion: pasar `parent_text_color` como parametro a `render_div`:

```cpp
void render_div(const HtmlBlock &b, lv_obj_t *parent, uint32_t inherited_color = 0x000000);
```

Si `b.css.has_color`, usar ese color. Si no, usar `inherited_color`.

### 7. Font size mapping

```cpp
static const lv_font_t *font_by_size(uint8_t px) {
    if (px >= 24) return &lv_font_montserrat_24;
    if (px >= 16) return &lv_font_montserrat_16;
    return &lv_font_montserrat_14;
}
```

### 8. Ejemplo HTML 4.01 que deberia funcionar

```html
<!DOCTYPE HTML PUBLIC "-//W3C//DTD HTML 4.01 Transitional//EN">
<html>
<body bgcolor="#C0C0C0">
  <div style="background-color:#000080;color:#FFFFFF;padding:8px;text-align:center">
    <b>MI SITIO WEB</b>
  </div>
  <div style="display:flex">
    <div style="width:30%;background-color:#E0E0E0;padding:4px">
      <b>Menu</b><br>
      <a href="/inicio">Inicio</a><br>
      <a href="/enlaces">Enlaces</a>
    </div>
    <div style="width:70%;padding:4px">
      <b>Bienvenido</b><br>
      Contenido principal con columnas.
    </div>
  </div>
  <div style="background-color:#008000;color:#FFF;padding:8px;text-align:center">
    SECCION VERDE
  </div>
</body>
</html>
```

## Pasos de implementacion

### Fase 1: Parser CSS (html_parser.h + html_parser.cpp)

1. Añadir `CssStyle` struct a `html_parser.h`.
2. Añadir campo `CssStyle css` a `HtmlBlock`.
3. Crear `parse_style()`, `parse_percent()`, `parse_px()`, `parse_border()` en
   `html_parser.cpp`.
4. En `handle_open`, leer `style` de cualquier tag y parsearlo.
5. Para `<div>`: fallback a `bgcolor` si no hay `style.background-color`.
6. Para `<td>/<th>`: leer `width` atributo directo (deprecated).

### Fase 2: Renderer CSS (browser.cpp)

1. Actualizar `render_div()` para usar `CssStyle` en vez de solo `bgcolor`.
2. Añadir soporte para `width` en columnas (usar `css.width` en vez de 50 fijo).
3. Añadir soporte para `color`, `font-size`, `text-align`, `padding`, `border`.
4. Añadir herencia de `color` de texto.
5. Crear `font_by_size()` helper.

### Fase 3: Compatibilidad con HTML 3.2

1. Los atributos deprecated (`bgcolor`, `width` en td, `<font color>`,
   `<center>`, `<body bgcolor>`) siguen funcionando como fallback.
2. Si hay `style` y atributo deprecated, `style` tiene prioridad.

### Fase 4: Actualizar demo

1. Actualizar `sample_page.h` con ejemplo HTML 4.01.
2. Probar con pagina de la SD.

## Verificacion

- `pio run` compila sin warnings.
- Flashear y probar:
  - Cabecera azul con texto blanco via `style="background-color:#000080;color:#FFF"`
  - Dos columnas 30/70 via `style="width:30%"` y `style="width:70%"`
  - Herencia de color de texto
  - Font size via `style="font-size:24px"`
  - Padding via `style="padding:8px"`
  - Border via `style="border:1px solid #000"`
  - `display:none` oculta un elemento
  - Fallback: `<div bgcolor="#000080">` sigue funcionando
  - Fallback: `<td width="30">` sigue funcionando

## Limitaciones (no se implementan)

- Selectores CSS (`.clase`, `#id`, `div > p`)
- Cascada y especificidad
- Float
- Position absolute/relative
- Media queries
- Animaciones
- Fuentes externas (solo montserrat 14/16/24)

## Notas

- El parser CSS es tolerante: propiedades no reconocidas se ignoran.
- Valores malformados se ignoran (no crash).
- Memoria: CssStyle ocupa ~24 bytes extra por HtmlBlock. Con 30 bloques
  ~720 bytes, insignificante en ESP32-S3 con PSRAM.
