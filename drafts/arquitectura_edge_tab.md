# Arquitectura: Tab-as-a-Service Edge Gateway (LoRa + WASM + Firefox)

Este documento describe la arquitectura de un Gateway SBC (Single Board Computer) diseñado para dar conectividad y poder de cómputo a zonas rurales mediante conexiones de bajo ancho de banda (LoRa/FSK) y máquinas virtuales basadas en WebAssembly (WASM) ejecutadas en pestañas de Firefox.

## 1. Visión General del Sistema (La Filosofía del Tab-as-a-Service)

A simple vista, el concepto de "rentar una pestaña de navegador" podría parecer insuficiente o generar dudas sobre su propósito. Sin embargo, su verdadero valor se revela al entender que funciona como **una ventana al mundo para microcontroladores de muy baja potencia**.

Dispositivos como el **ESP32-S3** o el nuevo **ESP32-P4** tienen la increíble capacidad de comunicarse fuera de redes convencionales desde distancias masivas (hasta 20 kilómetros usando LoRa/FSK). El problema es que carecen de la CPU y la RAM necesarias para negociar conexiones TLS modernas, cargar webs complejas o manejar APIs pesadas.

Por lo tanto, **lo que el cliente está rentando es la potencia computacional que su dispositivo no tiene**. La pestaña del navegador sirve como su "exocerebro": recibe un paquete minúsculo por radio, realiza todo el procesamiento pesado en internet, y le devuelve solo la información útil.

El Gateway (SBC en Go) actúa como traductor y orquestador. El cómputo pesado y la conexión a internet ocurren dentro de **pestañas aisladas de Firefox Headless**, utilizando WASM.

## 2. Flujo de Comunicación (El Encoder BiDi)

La magia del sistema radica en la ausencia de frameworks pesados (como Playwright o Puppeteer). Todo ocurre mediante conexiones puras:

1. **Cliente (ESP32):** Envía un paquete binario o hexadecimal en formato **TLV (Type-Length-Value)** a través de LoRa.
2. **Receptor (Radio LoRa):** Pasa la trama cruda al SBC por puerto serial.
3. **Gateway (Go):** 
   - Parsea el TLV para identificar al usuario y la carga útil.
   - Traduce este TLV a un comando **JSON-RPC** compatible con el protocolo **WebDriver BiDi**.
   - Se conecta por WebSockets al puerto de depuración remota de Firefox.
4. **Firefox (Host):** Recibe el comando BiDi y lo inyecta directamente en la pestaña del usuario (por ejemplo, disparando un evento en JavaScript o inyectando un mensaje al proceso WASM).
5. **Máquina Virtual (WASM):** Ejecuta la tarea pesada (HTTPS a Telegram, cifrado, acceso a bases de datos en IndexedDB).
6. **Respuesta:** Viaja de vuelta de WASM -> Firefox -> BiDi WebSocket -> Go Gateway -> TLV -> LoRa -> ESP32.

## 3. Aislamiento y Seguridad: User Contexts de Firefox

La elección de Firefox Headless es vital por su tecnología de contenedores (Multi-Account Containers / Contextual Identities).

- **Aislamiento Hermético:** A través de WebDriver BiDi, el Gateway puede abrir pestañas en un `userContext` específico. 
- **Cookies y Sesiones:** Cada pestaña/contexto tiene su propia caja de arena para Cookies, localStorage e IndexedDB. Si un usuario inicia sesión en su correo o guarda un token de Telegram, es matemáticamente imposible que otra pestaña acceda a esos datos.
- **VPN / Proxy por Pestaña:** Firefox permite configurar proxies (SOCKS5/HTTP) a nivel de contenedor. Esto significa que si un usuario paga por una VPN o un proxy dedicado, el Gateway puede asignar ese proxy **únicamente a la pestaña de ese usuario**. Su tráfico saldrá con la IP de la VPN, ofreciendo privacidad total y evadiendo bloqueos regionales, sin afectar al resto de usuarios en el SBC.

## 4. Potencial de WebAssembly (WASM) Hacia el Mundo

Al compilar código (Rust, Go, C++, Python) a WASM para que corra en la pestaña rentada, el usuario final obtiene:

1. **Bots de Telegram/WhatsApp:** El ESP32 solo dice "Envía X", la pestaña en WASM se encarga de negociar el TLS, armar el JSON y hacer la petición REST a Telegram.
2. **Micro-Hosting Alternativo (Alternet):** Alojar blogs o páginas personales servidas desde la base de datos de la pestaña (IndexedDB).
3. **Edge Computing Local:** Compresión de datos, criptografía pesada o algoritmos de enrutamiento que el ESP32 no tiene la memoria RAM ni la CPU para procesar.

## 5. Ecosistema de "Sistemas Preconfigurados" (One-Click)

Para facilitar la adopción, tu plataforma actuará casi como una App Store rural, ofreciendo plantillas listas para correr a un solo clic:

- **Despliegue Rápido:** Plantillas pre-empaquetadas en WASM (ej. Bot básico de Telegram, cliente de publicación para la Alternet, buzón de mensajes).
- **Configuración Mínima:** El cliente final solo necesita introducir un PIN y su token personal para inicializar su pestaña.
- **Seguridad Descentralizada (AES por Hardware):** Dado que el ESP32 cuenta con aceleración criptográfica AES por hardware, la llave privada o PIN nunca sale del rancho. El ESP32 cifra las tramas (y el token) por hardware antes de mandarlas por LoRa. Así, tu Gateway SBC y la pestaña en Firefox manejan el enrutamiento seguro sin exponer la llave principal.
- **Ventana al Mundo:** Con esta simplificación, un usuario sin conocimientos técnicos profundos obtiene acceso inmediato a la internet convencional o a la Alternet, empoderando su comunidad mediante infraestructura de muy bajo costo.

## 6. Integración de IA Gratuita (Scraping Automatizado)

En lugar de requerir costosas NPU o enormes cantidades de RAM para correr modelos de IA locales (LLMs), el Gateway optimiza los recursos utilizando las pestañas aisladas para acceder a IAs web gratuitas:
- **Automatización Headless:** A través de BiDi, el Gateway inyecta la consulta del usuario en la interfaz web de plataformas como ChatGPT, DeepSeek o Gemini.
- **Aislamiento de Cuentas:** Gracias a los User Contexts de Firefox, cada cliente puede tener iniciada su propia sesión de IA en su pestaña dedicada.
- **Cero Costo de Cómputo:** El SBC extrae (scrapea) la respuesta generada por los servidores externos y la devuelve por LoRa, ofreciendo inteligencia artificial de punta sin consumir CPU ni RAM local para la inferencia.

## 7. Topología de Cluster Distribuido (Microservicios)

Para escalar a nivel de centro de datos rural, el sistema se divide en un cluster físico para tolerancia a fallos y alto rendimiento:

- **Nodo Maestro (1x RK3588):** 
  - Actúa como Gateway de red y Balanceador de carga.
  - Recibe las conexiones físicas LoRa y aloja la base de datos principal y el hosting ultraligero (Go).
  - No ejecuta navegadores; su memoria se reserva estrictamente para enrutamiento y orquestación.
- **Nodos Obreros (Ej. 2x RK3576):** 
  - Son las "granjas de pestañas" (Tab Farms). 
  - Mantienen decenas de instancias de Firefox Headless abiertas.
- **Comunicación Interna:** El Nodo Maestro se comunica con los Nodos Obreros a través de una red local estándar Ethernet utilizando **WebSockets puros**. Envía los comandos BiDi (JSON-RPC) al puerto de depuración remota (ej. `192.168.1.101:9222`) del Obrero correspondiente.

Esta arquitectura garantiza que si una página web pesada crashea un nodo obrero, el Nodo Maestro sigue funcionando ininterrumpidamente, manteniendo la red LoRa activa al 100%.

---
*Nota: Este borrador fue generado automáticamente y almacenado en el directorio `drafts/` según las directivas del proyecto.*
