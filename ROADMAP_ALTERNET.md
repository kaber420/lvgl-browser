# Roadmap: Alternet & TLVGL

Este documento resume el progreso del proyecto de "Internet Retro" sobre radio (LoRa/FLRC) y define los próximos pasos para completar el ecosistema.

---

## ✅ Lo que hemos logrado hasta ahora (Completado)

### 1. Motor de Renderizado (PseudoHTML a TLVGL)
- [x] **Compilador Python Ligero:** Reemplazamos la necesidad de usar Chromium/Playwright. El nuevo `tlvgl_compiler.py` usa matemática pura para calcular coordenadas y anchos dinámicos instantáneamente.
- [x] **Formato Binario Absoluto:** El compilador empaqueta el HTML en bloques binarios puros (Tipos 0x10 a 0x14) listos para la pantalla del ESP32.
- [x] **Visor Dual (Simulador):** Se creó una interfaz web (`tlvgl_preview.html`) que simula la pantalla del ESP32 en dos modos: "Modo LVGL" (visual bonito) y "Modo Cajas" (matemático para depuración).

### 2. Arquitectura de Red y Servidor
- [x] **Servidor TCP de Pruebas:** Se programó `tlvgl_server.py` para probar el protocolo vía WiFi (peticiones `GET /pagina W=320 H=480`).
- [x] **Independencia de Transporte:** Se estableció que el payload visual (TLVGL) es 100% independiente del medio físico (LoRa, ESP-NOW, WiFi).

### 3. Diseño Conceptual y Enrutamiento (Drafts)
- [x] **Pseudo-IPs (10 Bytes):** Se diseñó el sistema jerárquico de ASN (2B) -> Zona (2B) -> Torre (2B) -> UUID (4B).
- [x] **Pseudo-BGP y OSPF:** Definición de routers ciegos que solo leen su parte de la cabecera, reduciendo el procesamiento a O(1).
- [x] **Cabeceras Comprimidas (3 Bytes):** Diseño para tráfico local usando *Short IDs* en tablas cacheadas para ahorrar máximo tiempo de aire.
- [x] **Mecanismos de Canal de Radio:** Análisis de MAC (CAD, FHSS, Slotted ALOHA, Balizas/Beacons globales) documentados para la capa física.
- [x] **Alternet Studio:** Plan maestro para construir un editor visual "Drag & Drop" que permita crear apps sin compilar C++.

---

## 🚧 Próximos Pasos (Lo que falta)

### Fase 1: Los Adaptadores de Transporte (Python)
Scripts que conectan el `tlvgl_compiler` con los módulos de radio físicos.
- [ ] **Adaptador MeshCore:** Script que fragmente el TLVGL (ej. 400 bytes a trozos de 200 bytes) y le ponga la cabecera MeshCore.
- [ ] **Adaptador ESP-NOW (Local):** Script similar optimizado para la cabecera corta local (3 bytes).
- [ ] **Comunicación Serial:** Lógica para inyectar estos fragmentos por UART hacia el ESP32 Gateway.

### Fase 2: El Firmware del Cliente (C++ en ESP32)
El código que corre en el reloj/dispositivo del usuario final.
- [ ] **Desfragmentador de Radio:** Reensamblar los trozos que llegan por el aire hasta completar la página TLVGL.
- [ ] **Parser TLVGL C++:** Leer el binario ensamblado (`[TYPE][LEN][DATA]`) y llamar a las funciones nativas de LVGL (ej. `lv_btn_create()`, `lv_label_create()`).
- [ ] **Motor de Eventos:** Cuando el usuario presiona un botón en LVGL, enviar de regreso un paquete LoRa solicitando la nueva página.

### Fase 3: Alternet Studio (Editor Visual)
- [ ] Construir la interfaz web "Drag & Drop".
- [ ] Generador de HTML: Exportar el diseño visual directamente a la carpeta `gateway/tlvgl/content/`.

### Fase 4: Enrutamiento Avanzado (Futuro)
- [ ] Implementar el router de zona (Pseudo-OSPF) en C++ para ESP32-S3.
- [ ] Implementar la Baliza Global (Beacon) para asignación dinámica de slots (DAMA).
- [ ] Soporte para imágenes JPEG a color sobre FLRC.
