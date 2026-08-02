# Plan: Corrección de Corrupción de Memoria en HTMLParser

## 1. El Problema: Corrupción de Heap por Punteros Huérfanos

En `src/html_parser.h` y `src/html_parser.cpp`, la pila para llevar el control de los elementos contenedores anidados (`<div>`, `<header>`, etc.) está implementada como un vector de punteros a elementos de otros vectores:

```cpp
std::vector<HtmlBlock *> stack_;
```

Cuando el parser encuentra un tag de apertura de contenedor, añade un nuevo `HtmlBlock` a `page_->blocks` o al vector `children` del nodo padre, y luego mete la dirección de ese nuevo bloque en `stack_`:

```cpp
if (stack_.empty()) {
    page_->blocks.push_back(div);
    stack_.push_back(&page_->blocks.back());
} else {
    stack_.back()->children.push_back(div);
    stack_.push_back(&stack_.back()->children.back());
}
```

### El Fallo de C++:
En C++, los elementos de un `std::vector` se almacenan en un bloque contiguo de memoria en el Heap. Cuando se llama a `.push_back()`, si el vector supera su capacidad actual, **se reserva un bloque de memoria nuevo más grande, se copian todos los elementos allí y se libera la memoria vieja.**
Esto invalida inmediatamente todos los punteros almacenados en `stack_` que apuntaban a las posiciones de memoria antiguas. A partir de ese momento, cualquier operación como `stack_.back()->children.push_back(...)` escribe en memoria ya liberada, corrompiendo la memoria del montón (Heap) del ESP32.

Esto explica por qué al cargar una página compleja como la de Netscape (que contiene docenas de DIVs anidados y bloques de texto), el microcontrolador sufría una corrupción silenciosa del Heap, congelando la ejecución en el renderizado y dejando la pantalla en "Cargando...".

---

## 2. La Propuesta de Solución: Pila de Índices (Index-based Stack)

Para evitar almacenar punteros que puedan moverse en memoria al reasignar los vectores, utilizaremos una pila de **índices de posición** (`std::vector<size_t> stack_indices_`). Al almacenar la ruta de acceso en lugar de la dirección de memoria directa, la estructura es 100% inmune a la reasignación de memoria.

Añadiremos un método privado helper `get_current_node()` en `HTMLParser` que resuelva la ruta dinámicamente:

```cpp
HtmlBlock* get_current_node() {
    if (stack_indices_.empty()) return nullptr;
    HtmlBlock* cur = &page_->blocks[stack_indices_[0]];
    for (size_t i = 1; i < stack_indices_.size(); ++i) {
        cur = &cur->children[stack_indices_[i]];
    }
    return cur;
}
```

---

## 3. Cambios Propuestos

### Modificar [html_parser.h](file:///home/kaber420/Documentos/proyectos/lvgl-test/src/html_parser.h)

Reemplazar `std::vector<HtmlBlock *> stack_;` por la pila de índices y la declaración del helper:

```diff
-    std::vector<HtmlBlock *> stack_;  // nesting stack for div containers
+    std::vector<size_t> stack_indices_;  // nesting stack indices for div containers
+    HtmlBlock *get_current_node();
```

### Modificar [html_parser.cpp](file:///home/kaber420/Documentos/proyectos/lvgl-test/src/html_parser.cpp)

#### Implementar `get_current_node()` y actualizar `reset` / `parse`:
```cpp
HtmlBlock *HTMLParser::get_current_node() {
    if (stack_indices_.empty()) return nullptr;
    HtmlBlock *cur = &page_->blocks[stack_indices_[0]];
    for (size_t i = 1; i < stack_indices_.size(); ++i) {
        cur = &cur->children[stack_indices_[i]];
    }
    return cur;
}

void HTMLParser::reset() {
    ...
-    stack_.clear();
+    stack_indices_.clear();
}
```

#### Actualizar `parse` para usar la pila de índices:
```cpp
void HTMLParser::parse(const char *html, size_t len, ParsedPage &out) {
    ...
    commit();
    // Auto-close any unclosed divs
-    while (!stack_.empty()) stack_.pop_back();
+    while (!stack_indices_.empty()) stack_indices_.pop_back();
    if (!title_.empty()) out.title = title_;
}
```

#### Actualizar `commit` para meter elementos usando `get_current_node()`:
```cpp
void HTMLParser::commit() {
    trim(cur_);
    if (cur_.empty()) return;
    HtmlBlock b;
    ...
-    if (stack_.empty())
-        page_->blocks.push_back(b);
-    else
-        stack_.back()->children.push_back(b);
+    if (stack_indices_.empty())
+        page_->blocks.push_back(b);
+    else
+        get_current_node()->children.push_back(b);
    cur_.clear();
}
```

#### Actualizar `handle_open` (para BR, HR, IMG y DIV):
```cpp
    if (n == "br") {
        commit();
        HtmlBlock b(HtmlBlock::BLOCK_BR);
-        if (stack_.empty()) page_->blocks.push_back(b);
-        else stack_.back()->children.push_back(b);
+        if (stack_indices_.empty()) page_->blocks.push_back(b);
+        else get_current_node()->children.push_back(b);
        return;
    }
    if (n == "hr") {
        commit();
        HtmlBlock b(HtmlBlock::BLOCK_HR);
-        if (stack_.empty()) page_->blocks.push_back(b);
-        else stack_.back()->children.push_back(b);
+        if (stack_indices_.empty()) page_->blocks.push_back(b);
+        else get_current_node()->children.push_back(b);
        return;
    }
    if (n == "img") {
        commit();
        HtmlBlock b(HtmlBlock::BLOCK_IMG);
        b.text = alt.empty() ? "Imagen" : alt;
-        if (stack_.empty()) page_->blocks.push_back(b);
-        else stack_.back()->children.push_back(b);
+        if (stack_indices_.empty()) page_->blocks.push_back(b);
+        else get_current_node()->children.push_back(b);
        return;
    }
    if (n == "div" || n == "header" || n == "footer" || n == "nav") {
        commit();
        HtmlBlock div(HtmlBlock::BLOCK_DIV);
        if (!bgcolor.empty()) {
            div.bg = parse_hex_color(bgcolor);
            div.has_bg = true;
        }
-        if (stack_.empty())
-            page_->blocks.push_back(div);
-        else
-            stack_.back()->children.push_back(div);
-        if (stack_.empty())
-            stack_.push_back(&page_->blocks.back());
-        else
-            stack_.push_back(&stack_.back()->children.back());
+        if (stack_indices_.empty()) {
+            page_->blocks.push_back(div);
+            stack_indices_.push_back(page_->blocks.size() - 1);
+        } else {
+            HtmlBlock *parent = get_current_node();
+            parent->children.push_back(div);
+            stack_indices_.push_back(parent->children.size() - 1);
+        }
        return;
    }
```

#### Actualizar `handle_close`:
```cpp
    if (n == "div" || n == "header" || n == "footer" || n == "nav") {
        commit();
-        if (!stack_.empty()) stack_.pop_back();
+        if (!stack_indices_.empty()) stack_indices_.pop_back();
        return;
    }
```

---

## 4. Verificación

1. Compilar localmente con PlatformIO (`pio run`) para asegurar que no hay warnings ni errores de sintaxis en el microcontrolador.
2. Cargar en el dispositivo y navegar a la página de clima de Netscape.
3. El proceso debe finalizar la descarga de 23.7KB, renderizar los 6 bloques principales de divs y textos, y actualizar el status bar y el título de la página en pantalla sin congelarse.
