# Arquitectura de Motor Dual (Dual-Engine) - Proyecto Alternet

Este documento técnico describe la arquitectura de renderizado del lado del servidor (Gateway) diseñada para el proyecto Alternet. El sistema emplea un enfoque de "Motor Dual" para equilibrar rendimiento bruto con capacidades de evasión de sistemas anti-bots (CAPTCHAs), sirviendo ambas soluciones a un cliente agnóstico (ESP32).

## 1. Visión General del Sistema

El Gateway Server actúa como un proxy inverso y motor de transcodificación. Su propósito principal es navegar por la web moderna, ejecutar el DOM/JavaScript, y traducir las posiciones absolutas de los elementos visuales a un formato binario extremadamente ligero (TLV) para que un microcontrolador (ESP32) con recursos limitados pueda renderizarlos en una pantalla mediante LVGL.

Para resolver los desafíos de bloqueo por parte de firewalls de capa 7 (como Google y Cloudflare), el Gateway implementa dos motores intercambiables:

```mermaid
graph TD
    A[ESP32 / Cliente TCP] -->|Petición URL| B(Gateway Server - main.py)
    B --> C{Motor de Renderizado}
    
    C -->|Ruta A: Velocidad| D[Motor Playwright<br>renderer.py]
    C -->|Ruta B: Anti-Bot| E[Motor Raw BiDi<br>renderer_raw.py]
    
    D -->|Extracción DOM| F[Coordenadas X, Y, W, H]
    E -->|Extracción DOM| F
    
    F --> G[Encoder TLV<br>encoder.py]
    G -->|Payload Binario| A
```

## 2. Abstracción del Cliente (ESP32)

El diseño principal de esta arquitectura radica en la **Abstracción del Cliente**. El firmware del ESP32 está diseñado como una "terminal tonta". No sabe qué es HTML, CSS, Flexbox, WebSockets ni Playwright. 

El ESP32 únicamente espera un paquete binario con la siguiente estructura:
1. Longitud total del payload (4 bytes).
2. Flujo continuo de etiquetas TLV (Tag-Length-Value), donde cada etiqueta define un rectángulo matemático estricto (`X`, `Y`, `Ancho`, `Alto`).

Gracias a esta abstracción, el servidor Gateway puede intercambiar motores de renderizado en caliente sin necesidad de alterar una sola línea de código en C++ dentro del ESP32.

## 3. Especificaciones de los Motores

### 3.1. Motor 1: Playwright Orchestrator (`renderer.py`)
- **Propósito:** Máximo rendimiento, orquestación de múltiples pestañas, manejo de promesas de red de alto nivel y estabilidad concurrente.
- **Protocolo interno:** Juggler (Protocolo propietario sobre CDP).
- **Inyección de Scripts:** Utiliza `page.evaluate()` nativo del framework.
- **Casos de Uso:** Motores de búsqueda permisivos (DuckDuckGo, Bing), páginas de lectura (Wikipedia), foros, y sitios que no apliquen validación heurística de automatización.
- **Desventaja:** Deja huellas digitales inherentes (`navigator.webdriver = true`, perfiles de ejecución predecibles) que disparan defensas anti-bots en dominios altamente protegidos.

### 3.2. Motor 2: Raw WebSocket BiDi (`renderer_raw.py`)
- **Propósito:** Evasión pura, suplantación humana y persistencia de sesión a bajo nivel.
- **Protocolo interno:** Chrome DevTools Protocol (CDP) crudo, el cual es el estándar fundacional detrás de WebDriver BiDi.
- **Implementación:** 
  - El servidor lanza un proceso binario de navegador puro (Ej. Chromium) con el flag `--remote-debugging-port=9222`.
  - Python establece una conexión pura de sockets (`websockets`) hacia el puerto expuesto.
  - Se envían comandos JSON-RPC 2.0 puros (Ej. `{"method": "Page.navigate", "params": {"url": "..."}}`).
- **Casos de Uso:** Google Search, Cloudflare Turnstile, portales bancarios, y cualquier sitio con validación de automatización.
- **Ventaja:** Al no utilizar un orquestador comercial, el DOM del navegador permanece intacto. El sistema utiliza una carpeta de perfil local persistente (`raw_profile`), acumulando cookies y puntaje de confianza algorítmica con el tiempo, haciendo indistinguible la sesión de la de un humano real.

## 4. Pipeline de Transcodificación

Ambos motores están obligados, por interfaz implícita, a retornar el mismo tipo de estructura de datos hacia la capa de codificación.

1. **Inyección JS:** El motor inyecta un TreeWalker en el DOM.
2. **Cálculo de Bounding Box:** Se invoca `getBoundingClientRect()` en cada nodo textual o interactivo. Las medidas relativas (flex, grid) colapsan en coordenadas absolutas de pantalla.
3. **Serialización a Diccionario Python:**
   ```python
   [
     {"type": "link", "x": 100, "y": 200, "w": 50, "h": 20, "text": "Click aquí", "action": "https..."},
     {"type": "text", "x": 10,  "y": 10,  "w": 300, "h": 50, "text": "Título", "style": 1}
   ]
   ```
4. **Empaquetado TLV (`encoder.py`):** El diccionario estándar es comprimido utilizando la especificación de Alternet (0x01 Texto, 0x02 Enlace, 0x03 Input). Se aplica protección contra desbordamiento (`overflow`) en caso de páginas kilométricas (cortando coordenadas Y > 65535, límite de enteros de 16-bits).

## 5. Escalabilidad Futura
La arquitectura de Motor Dual permite agregar "Motores" adicionales en el futuro (por ejemplo, un motor de renderizado de texto puro en consola como Lynx, o un motor nativo en C) sin alterar ni la comunicación de red ni el cliente embebido.
