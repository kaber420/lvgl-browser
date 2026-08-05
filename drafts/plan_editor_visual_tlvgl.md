# Plan: Editor Visual Drag & Drop para TLVGL

## El Problema
Actualmente, para crear una página que se vea en el ESP32 a través de LoRa, alguien tiene que escribir código HTML a mano (etiquetas `<h1>`, `<button>`, etc.) y guardarlo en la carpeta `content/`. Esto no es amigable para el usuario final.

## La Solución: "Alternet Studio"
Un editor visual web (WYSIWYG) que funciona en cualquier navegador de escritorio o móvil. El usuario no ve nada de código; solo arrastra componentes visuales a un lienzo que tiene la forma y tamaño exacto de la pantalla del ESP32 (ej: 320x480).

---

## 1. Arquitectura del Editor

El editor será una aplicación web moderna puramente en el frontend (HTML5 / JS / CSS).

### El Lienzo (Canvas)
- Un rectángulo fijo en el centro de la pantalla que simula la pantalla del dispositivo (configurable: 240x320, 320x480).
- Permite arrastrar y soltar (Drag & Drop) elementos directamente al lienzo.

### Barra de Herramientas (Componentes)
El usuario puede arrastrar estos "Widgets" (que representan exactamente lo que soporta el compilador TLVGL):
1.  **Texto Gigante** → Genera un `<h1>`
2.  **Texto Normal** → Genera un `<p>`
3.  **Botón** → Genera un `<a>` o `<button>`
4.  **Campo de Texto** → Genera un `<input>`
5.  **Icono / Imagen** → Genera un placeholder para `TYPE_ABS_IMAGE`

### Panel de Propiedades
Al hacer clic en un botón o texto en el lienzo, se abre un panel lateral donde el usuario puede definir:
- **Texto:** Lo que dice el botón.
- **Acción (Link):** A qué página te lleva al presionarlo (ej: `/chat.html` o enviar un comando).
- **Nombre de Variable:** (Para los inputs) Cómo se llama el dato cuando se envía.

---

## 2. El Flujo de Trabajo "Zero Compilation"

Lo más potente de este editor es que **elimina la necesidad de compilar código C++** para cambiar la interfaz gráfica del dispositivo de hardware.

**Flujo paso a paso:**
1. El usuario abre el Editor en su navegador.
2. Arrastra botones, escribe textos y diseña su aplicación o tablón de anuncios.
3. Le da al botón **"Guardar"**.
4. El Editor traduce visualmente esa interfaz a un archivo HTML estático ultra-simple (el formato que lee nuestro compilador).
5. El archivo se guarda en la carpeta `gateway/tlvgl/content/`.

¡Listo! La próxima vez que un usuario desde la calle con su ESP32 envíe la petición LoRa `GET /pagina`, el Servidor TLVGL lee ese nuevo HTML, lo convierte a bytes al vuelo, y lo transmite por radio. **El creador hizo una app de hardware arrastrando botones en una web.**

---

## 3. Implementación Técnica Sugerida

Para construir el editor, se recomienda usar una tecnología ligera:

*   **Motor Drag & Drop:** Librerías como `SortableJS` o directamente el API nativo de HTML5 Drag and Drop.
*   **Framework (Opcional):** Vue.js o React (para manejar fácilmente el estado de los componentes), o simplemente Vanilla JS para mantenerlo ligero y retro.
*   **Simulador Interno:** El editor podría integrar el archivo `tlvgl_preview.html` que ya construimos. De ese modo, puedes alternar entre "Modo Diseño" (bonito) y "Modo TLVGL" (las cajas matemáticas crudas).

### Ejemplo de Exportación Automática
El usuario diseña visualmente una pantalla de "Login". Al darle Guardar, el editor escupe este código invisiblemente a la carpeta del servidor:

```html
<!-- Generado automáticamente por Alternet Studio -->
<h1 style="color:red">Ingresar a la Red</h1>
<p>Escribe tu nombre:</p>
<input id="user_name" placeholder="Tu nombre...">
<a href="/entrar.html">Conectar</a>
```
Ningún humano tuvo que escribir ese código.

---

## 4. Evolución Futura
- **Plantillas (Templates):** Poder cargar "Apps" pre-hechas como "Chat Grupal", "Estación Meteorológica", "Foro de Noticias" y solo cambiarles el título.
- **Simulador Interactivo:** Un botón de "Probar" en el editor web que simule exactamente cómo se comportaría en el ESP32 antes de publicarlo en la torre de radio.
