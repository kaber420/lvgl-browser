# Decisiones de Arquitectura: Motor de Renderizado

Este documento recopila las respuestas y decisiones de arquitectura tomadas respecto al diseño del Gateway Server (Servidor Transcodificador) del proyecto Alternet.

## 1. ¿Playwright solo usa Chromium?
No. Playwright es un framework que soporta nativamente **Chromium**, **Firefox** y **WebKit** (Safari).
Sin embargo, no utiliza los navegadores estándar instalados en el sistema operativo del usuario. En su lugar, descarga versiones personalizadas y parcheadas (como su propio binario de Firefox) para poder inyectar código e instrumentar el navegador mediante su protocolo interno (Juggler). Por defecto, su motor más estable y utilizado es Chromium.

## 2. ¿Qué es mejor: API/WebSockets puros vs Selenium/Playwright?
Para las restricciones de este proyecto, la aproximación de **WebSockets Crudos (Raw BiDi/CDP)** es infinitamente superior a utilizar frameworks comerciales de automatización como Selenium o Playwright. 

Razones:
* **Evasión de Anti-Bots (CAPTCHAs):** Herramientas como Selenium o Playwright modifican intrínsecamente el navegador (por ejemplo, inyectando la variable `navigator.webdriver = true` en JavaScript). Los sistemas de seguridad modernos (Google, Cloudflare) detectan estas firmas instantáneamente y bloquean la solicitud lanzando páginas de CAPTCHA.
* **Ligereza y Control:** Al hacer nuestra propia implementación de WebSockets (hablando directamente con el puerto de depuración del navegador), tenemos el control absoluto a bajo nivel, eliminando intermediarios pesados y haciéndolo totalmente indetectable como robot.
* **Sesiones Reales:** Usando WebSockets puros, el navegador almacena sus cookies y estado en una carpeta física, ganándose la confianza de los firewalls con el tiempo (se comporta igual que un usuario real).

## 3. Arquitectura de Motor Dual (Dual-Engine)
Se ha diseñado el Gateway Server para soportar ambas aproximaciones simultáneamente a través de un patrón de **Motor Dual**.

El servidor abstrae la capa de obtención de datos, de modo que el ESP32 (el cliente final) es completamente agnóstico al motor que se esté utilizando en el backend. El ESP32 siempre recibirá un flujo de bytes estructurado en formato binario TLV con coordenadas matemáticas (X, Y, Ancho, Alto), sin importar de dónde provengan.

Actualmente el sistema soporta intercambiar entre:
- **Motor Playwright (`renderer.py`):** Útil por su increíble velocidad de renderizado para páginas que no poseen protección anti-bots agresiva (como DuckDuckGo, Bing, Wikipedia).
- **Motor Raw BiDi/CDP (`renderer_raw.py`):** El motor principal, construido mediante WebSockets crudos que se conectan directamente al navegador Chromium/Firefox por debajo, garantizando invisibilidad ante sistemas anti-bots y evasión de CAPTCHAs.
