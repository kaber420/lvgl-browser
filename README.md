# Navegador Web ESP32-S3 (LVGL 9)

![Oldternet](oldternet.jpg)

Este es un proyecto de navegador web de estilo retro diseñado para ejecutarse en un microcontrolador ESP32-S3 utilizando una pantalla TFT de 3.5 pulgadas y la librería gráfica LVGL (versión 9).

## Características Actuales
- **Conexión HTTPS:** Capaz de navegar en sitios web seguros usando `WiFiClientSecure` y `HTTPClient`.
- **Modo Escritorio:** La página se renderiza en un contenedor virtual de 980 píxeles de ancho para preservar la estructura original del sitio web (navegando mediante scroll en todas las direcciones).
- **Parser HTML:** Analizador HTML nativo simplificado, optimizado para etiquetas básicas (div, p, b, i, img, a, marquee, etc.) y atributos como `bgcolor` y colores hexadecimales.
- **Soporte de Imágenes (LVGL 9):** Carga y visualización de imágenes reales (JPEG, PNG, GIF y BMP) de forma dinámica y asíncrona mediante el sistema de memoria PSRAM del ESP32-S3. Los decodificadores están integrados desde la versión 9 de LVGL (`LV_USE_LODEPNG`, `LV_USE_TJPGD`, `LV_USE_GIF`, `LV_USE_BMP`).
- **Navegación Offline:** Soporte para leer y procesar archivos `.html` desde una tarjeta microSD integrada.

## Hardware
- **Placa:** ESP32-S3-DevKitC-1 (Flash de 16MB, PSRAM tipo OPI activada).
- **Pantalla:** Pantalla táctil TFT de 3.5" (Rotación manejada para adaptarse a la resolución y modo).

## Software & Dependencias (PlatformIO)
- Framework: Arduino.
- Interfaz de Usuario: `lvgl/lvgl@^9.5.0`
- Gráficos/Driver: `moononournation/GFX Library for Arduino@^1.6.0`

## Notas Importantes para el Desarrollo
- **Versión de LVGL:** Se utiliza **LVGL 9.5.0**. Cuidado con las nomenclaturas antiguas (v8). Por ejemplo, los decodificadores de imágenes se habilitan con `LV_USE_LODEPNG` y `LV_USE_TJPGD`, NO con `LV_USE_PNG` ni `LV_USE_SJPG`. Y el widget de imagen es `lv_image_create`, no `lv_img_create`.
- **Carga Binaria de Datos:** Al utilizar `HTTPClient`, los archivos binarios (imágenes) deben guardarse y asignarse copiando su longitud total (`body.assign(s.c_str(), s.length())`) para evitar interrupciones por bytes nulos (`\0`).
- **Tareas Asíncronas:** Se utiliza una tarea de FreeRTOS (`HttpFetcher`) para hacer el fetching de las URL y de las imágenes para no bloquear el bucle gráfico de LVGL en el núcleo principal.

## Configuración Inicial (MicroSD)
Para que el ESP32-S3 se conecte rápidamente a tu red, debes crear los siguientes archivos en la raíz de tu tarjeta microSD. Esto evita tener que reprogramar el dispositivo cada vez que cambias de red.

### 1. `wifi.txt`
Crea un archivo llamado `wifi.txt` con tus credenciales de red WiFi. El formato debe ser el siguiente:
```text
    ssid=MiRedWifi
    pass=MiClave123
```

### 2. `config.txt` (Opcional)
Crea un archivo llamado `config.txt` para establecer configuraciones adicionales del sistema o preferencias del navegador web (como página de inicio por defecto, a futuro brillo de pantalla, etc.). El formato es el siguiente:
```text
    homepage=http://example.com/    <- pagina de inicio (URL o archivo local como /index.html)
```
