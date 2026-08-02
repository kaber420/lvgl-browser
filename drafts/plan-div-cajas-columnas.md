# Plan: soporte de cajas (`<div>`) y columnas para cabeceras

Objetivo: que el navegador retro pueda renderizar barras de color (cabeceras,
menus, pies) y columnas, usando etiquetas HTML tipo `div` con atributos
sencillos estilo HTML 3.2 (sin CSS moderno).

## Estado actual (diciembre de la funcionalidad)

- `html_parser.cpp:235`: `<div>`, `<section>`, `<td>`, `<th>`, `<table>`, etc.
  solo llaman a `commit()`. Actúan como separadores de párrafo, nada más.
- No se leen atributos de estilo (`bgcolor`, `width`, `align`, `style`).
- `browser.cpp:443` (`render_block`) dibuja una lista vertical plana:
  labels, headings, `<hr>`, `<marquee>`, imágenes. Sin cajas ni columnas.
- Ya existe el patrón de "barra de color" en `render_marquee` (`browser.cpp:506`):
  un `lv_obj` con fondo `0x000080` y un label amarillo dentro. Es la base
  para las cajas nuevas.

## Diseño

### 1. Nuevo tipo de bloque en `HtmlBlock`

En `html_parser.h` añadir:

```cpp
enum Type : uint8_t {
    ...
    BLOCK_DIV,      // caja con fondo y children anidados
};
```

Campos nuevos en `HtmlBlock`:

```cpp
uint32_t bg = 0xFFFFFF;    // color de fondo (de bgcolor, si viene)
bool     has_bg = false;   // true si se especifico bgcolor
std::vector<HtmlBlock> children; // bloques anidados dentro de la caja
```

**No hay campo `cols`.** Las columnas se detectan automaticamente en el
renderer: si un `<div>` tiene exactamente 2 hijos que son ambos `<div>`,
se dibujan en fila (columnas). Si tiene mas hijos, se apilan verticalmente.
Esto es estandar HTML: anidar divs, no atributos custom.

### 2. Parser: detectar contenedores y atributos

En `html_parser.cpp`:

#### 2a. Leer `bgcolor` en `handle_open`

Añadir una funcion helper para parsear colores hex:

```cpp
static uint32_t parse_hex_color(const std::string &s) {
    // "#RRGGBB" o "RRGGBB" -> uint32_t (0xRRGGBB)
    // Si no es valido, devolver 0xFFFFFF (blanco)
}
```

En `handle_open`, cuando el tag es `<div>` (o `<header>`, `<footer>`, `<nav>`):
leer `bgcolor` con `attr()` y pasarselo al bloque nuevo.

#### 2b. Pila de contenedores + commit() modificado

Estado nuevo en el parser:

```cpp
std::vector<HtmlBlock*> stack_;  // pila de contenedores anidados
```

Cambios en `commit()`:

```cpp
void HTMLParser::commit() {
    trim(cur_);
    if (cur_.empty()) return;
    HtmlBlock b;
    // ... rellena tipo, texto, bold, italic, etc. (igual que ahora) ...
    if (stack_.empty())
        page_->blocks.push_back(b);   // nivel raiz
    else
        stack_.back()->children.push_back(b);  // dentro de un div
    cur_.clear();
}
```

#### 2c. Apertura y cierre de contenedores

En `handle_open`, para `<div>`, `<header>`, `<footer>`, `<nav>`:

```cpp
if (n == "div" || n == "header" || n == "footer" || n == "nav") {
    commit();  // vacia texto pendiente
    HtmlBlock div(HtmlBlock::BLOCK_DIV);
    div.bg = parse_hex_color(attr(s, e, "bgcolor"));
    div.has_bg = (attr(s, e, "bgcolor") != "");
    stack_.push_back(/* puntero al bloque en children o page_ */);
    return;
}
```

En `handle_close`, para los mismos tags:

```cpp
if (n == "div" || n == "header" || n == "footer" || n == "nav") {
    commit();  // vacia texto pendiente dentro del div
    if (!stack_.empty()) {
        HtmlBlock div = std::move(*stack_.back());
        stack_.pop_back();
        if (stack_.empty())
            page_->blocks.push_back(std::move(div));
        else
            stack_.back()->children.push_back(std::move(div));
    }
    return;
}
```

Nota: el `<center>` y `<b>` dentro de un `<div>` siguen usando los
contadores globales (`center_`, `bold_`, etc.). Funciona con HTML
bien formado. No es perfecto pero es suficiente para un browser retro.

#### 2d. `<table>` se ignora por ahora

`<table>`, `<tr>`, `<td>`, `<th>` se quedan como `commit()` (sin soporte
de columnas via tabla). Se puede añadir como fase 2 despues.

### 3. Renderer: cajas de color y auto-deteccion de columnas

En `browser.cpp`, nuevo `render_div(const HtmlBlock &b)`:

```
render_div(b):
  box = lv_obj_create(content_)
  lv_obj_set_width(box, lv_pct(100))
  lv_obj_set_style_border_width(box, 0, 0)
  lv_obj_set_style_radius(box, 0, 0)
  lv_obj_set_style_pad_all(box, 4, 0)

  if (b.has_bg):
    lv_obj_set_style_bg_color(box, lv_color_hex(b.bg), 0)
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0)

  // Auto-deteccion de columnas:
  bool is_cols = (b.children.size() == 2
                  && b.children[0].type == BLOCK_DIV
                  && b.children[1].type == BLOCK_DIV);

  if (is_cols):
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW)
    for (child in b.children):
      child_box = lv_obj_create(box)
      lv_obj_set_width(child_box, lv_pct(50))  // 2 columnas iguales
      render_div_child(child_box, child)       // recursivo
  else:
    // Renderiza texto y children como bloque vertical
    if (!b.text.empty()):
      label = lv_label_create(box)
      lv_label_set_text(label, b.text.c_str())
      lv_obj_set_style_text_color(label, is_dark(b.bg) ? white : black)
    for (child in b.children):
      render_div_child(lv_obj_create(box), child)  // recursivo
```

En `render_block`, despachar `b.type == BLOCK_DIV` -> `render_div(b)`.

### 4. Heuristica de color de texto

Sin CSS, si hay `bgcolor` oscuro (luminancia < ~128) usar texto blanco;
si es claro, texto negro. Funcion helper:

```cpp
static bool is_dark(uint32_t rgb) {
    uint8_t r = (rgb >> 16) & 0xFF;
    uint8_t g = (rgb >> 8)  & 0xFF;
    uint8_t b =  rgb        & 0xFF;
    return (0.299f * r + 0.587f * g + 0.114f * b) < 128.0f;
}
```

### 5. Ejemplo HTML que deberia funcionar

Cabecera azul (1 div, 1 hijo = bloque simple):
```html
<div bgcolor="#000080">
  <center><b>MI CABECERA</b></center>
</div>
```

Dos columnas (1 div con 2 hijos div = auto-deteccion):
```html
<div bgcolor="#C0C0C0">
  <div>Menu<br>Inicio<br>Contacto</div>
  <div>Contenido principal...</div>
</div>
```

Combinacion (cabecera + columnas + contenido):
```html
<div bgcolor="#000080">
  <center><b>MI SITIO</b></center>
</div>
<div bgcolor="#C0C0C0">
  <div>Menu</div>
  <div>Bienvenido a mi sitio...</div>
</div>
<p>Texto normal debajo de las columnas.</p>
```

## Pasos de implementacion

1. `html_parser.h`:
   a. Añadir `BLOCK_DIV` al enum `Type`.
   b. Añadir campos `bg`, `has_bg`, `children` a `HtmlBlock`.
   c. Añadir `std::vector<HtmlBlock*> stack_` al parser.

2. `html_parser.cpp`:
   a. Crear `parse_hex_color()` helper.
   b. Modificar `commit()` para insertar en `stack_.back()->children` si
      hay stack, o en `page_->blocks` si esta vacio.
   c. En `handle_open`: reconocer `<div>/<header>/<footer>/<nav>`, leer
      `bgcolor`, crear bloque y apilarlo en `stack_`.
   d. En `handle_close`: reconocer los mismos tags, hacer commit, desapilar
      el bloque y empujarlo al nivel padre.

3. `browser.cpp`:
   a. Crear `is_dark()` helper.
   b. Crear `render_div()` con auto-deteccion de columnas (2 hijos div ->
      flex row al 50%, si no -> bloque vertical).
   c. Añadir despacho de `BLOCK_DIV` en `render_block`.

4. Actualizar `sample_page.h` con un ejemplo de cabecera y columnas para
   probar sin WiFi.

## Verificacion

- `pio run` compila sin warnings nuevos (hay `-Wall` en `platformio.ini`).
- Flashear y cargar una pagina local con divs de colores y columnas.
- Comprobar: cabecera azul con texto blanco, menu de 2 columnas, scroll
  vertical del contenido sigue funcionando.
- Probar anidamiento profundo (div dentro de div dentro de div) para
  verificar que el stack no se rompe.

## Riesgos / notas

- Memoria: `std::vector<HtmlBlock>` recursivo (un HtmlBlock contiene
  un vector de HtmlBlock). Cada bloque ocupa ~64 bytes + texto. Con 20 divs
  anidados ~2-3 KB, aceptable para ESP32-S3 con PSRAM.
- Contadores globales (`bold_`, `italic_`, `center_`): si hay tags mal
  cerrados entre divs hermanos, el estado se contamina. Funciona con HTML
  bien formado; el parser ya es tolerante (auto-cierra al final).
- `<table>` queda pendiente para fase 2. Los `<td>` actuales siguen siendo
  solo separadores de bloque.
- No se implementa CSS real (`style="..."`, `float`, etc.): solo atributos
  simples estilo 1998, que es lo coherente con el proyecto.
