# Lluvia de Ideas y Casos de Uso (Alternet / TLVGL)

Este documento recopila conceptos, casos de uso y visiones a futuro para la red mesh (Alternet) usando el formato TLVGL sobre LoRa/FLRC/ESP-NOW.

---

## 1. Casos de Uso Sociales (Más allá de un simple walkie-talkie)

A diferencia de las redes LoRa tradicionales que solo ofrecen texto plano en una terminal aburrida, TLVGL permite que los nodos se sientan como aplicaciones móviles modernas.

*   **Chats Privados y Grupales:** Interfaz con burbujas de texto, botones de "Enviar" y listas de contactos interactivos.
*   **Salas Abiertas (Socialización):** Espacios públicos similares a foros o BBS de los 90s, pero con botones táctiles para entrar a canales como `<button>Sala General</button>` o `<button>Mercado Local</button>`.
*   **Tablones de Anuncios:** Listas ordenadas donde los usuarios pueden publicar servicios, noticias locales o intercambios.
*   **Canales Oficiales y Alertas:** Textos con formato para llamar la atención. Por ejemplo, una alerta meteorológica puede llegar como un gran texto rojo (`<h1 style="color:red">ALERTA</h1>`) que salta en la pantalla del usuario.

## 2. Experiencia Gráfica sin Overhead (La Magia de LVGL)

### Iconos Integrados (Cero consumo de datos)
En lugar de transmitir imágenes pesadas por radio para los íconos de la interfaz, el sistema aprovecha las fuentes de símbolos (como FontAwesome) que ya vienen integradas en la memoria del ESP32 mediante LVGL.
*   **Cómo funciona:** El servidor transmite un simple carácter Unicode de 3 bytes (ej: `\xef\x80\x95`).
*   **Resultado:** En la pantalla del usuario se dibuja un icono de "Casa" o "Usuario" en alta resolución, ocupando casi nulo tiempo de aire en la red.

### Imágenes Reales sobre FLRC
El protocolo TLVGL ya tiene reservado el tipo `TYPE_ABS_IMAGE = 0x14`.
*   Para nodos conectados a través de enlaces rápidos como **FLRC (1.3 Mbps) o ESP-NOW**, el ancho de banda es suficiente para enviar fotos de perfil (avatares) o imágenes pequeñas.
*   **El Límite Dorado (50 KB):** El sistema impondrá un límite estricto de 50 KB para las imágenes. Esto garantiza que ninguna transmisión bloquee la red por más de ~0.5 segundos en FLRC.
*   **Eficiencia JPEG en pantallas pequeñas:** Una pantalla típica de ESP32 (como 3.5" a 320x480) tiene solo 0.15 Megapíxeles. Una imagen JPEG a esa resolución, incluso a buena calidad, pesa solo entre 15 KB y 25 KB. Gracias al poder del ESP32-S3 (y su decodificación JPEG por hardware), la red puede mandar una imagen a color a pantalla completa usando una fracción del límite de 50 KB, renderizándose casi instantáneamente.

### Adaptación de Contenido según el Transporte
Como el Gateway (o el enrutador Pseudo-OSPF) sabe a través de qué tipo de enlace está conectado un cliente, el compilador TLVGL puede adaptar la página al vuelo:
*   **Usuario en FLRC:** El servidor compila la versión rica de la página, incluyendo imágenes, avatares y colores.
*   **Usuario en LoRa raw (lento):** El servidor omite el bloque `0x14` de imágenes, reemplazándolas automáticamente por un icono básico `[🖼️ Imagen]`. Así se garantiza que la página cargue en menos de un segundo y la red lenta no se congestione.

---

## 3. Visión a Largo Plazo

El objetivo es que los usuarios en la ciudad sientan que están usando una "App" nativa en su teléfono o smartwatch, pero que en realidad es una interfaz gráfica enviada desde el aire a un hardware de $3 USD. 

---

## 4. Optimización de Red (Capa MAC Avanzada)

### El "Tablero de Anuncios" Global (Beaconing)
Para administrar de forma ultra eficiente a múltiples usuarios y no saturar el tiempo de aire con respuestas individuales, el Gateway puede actuar como un director de orquesta emitiendo una **Baliza Global (Beacon)** periódica.

*   **¿Qué es?** Un solo paquete *Broadcast* que todos los nodos en la zona de cobertura escuchan simultáneamente.
*   **¿Qué contiene?**
    1.  **Asignación dinámica de slots (DAMA):** Indica qué usuarios tienen permiso de hablar en los siguientes milisegundos. Si alguien pidió una imagen grande, se le asignan múltiples slots contiguos de descarga.
    2.  **Reporte global de paquetes perdidos (NACKs agrupados):** En lugar de decirle a cada nodo individualmente qué fragmentos faltaron, el tablero anuncia: *"Me falta el fragmento 4 del usuario A y el 12 del usuario B"*.
    3.  **Avisos de tráfico (Paging):** Indica a los nodos si tienen mensajes pendientes, permitiendo que si no están en la lista, se vuelvan a dormir (Deep Sleep) inmediatamente.
*   **Ventaja radical:** Elimina todo el tráfico de control uno-a-uno (unicast). Ahorra muchísimo tiempo de aire, reduce colisiones a cero y multiplica la duración de las baterías de los nodos receptores.
