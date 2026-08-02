# Diseño de Protocolo: Red Mesh Jerárquica LoRa (10-Bytes)

Este documento describe la especificación del protocolo de red a nivel de enlace y red (capas 2 y 3 customizadas) para la comunicación Mesh LoRa del Cyberdeck Retro. Utiliza un esquema de direccionamiento jerárquico de 10 bytes optimizado para enrutamiento inter-zona (pseudo-BGP), enrutamiento intra-zona (pseudo-OSPF) y compresión de cabeceras locales.

---

## 1. Estructura de la Dirección de Red (10 Bytes)

La dirección completa para identificar de forma unívoca a cualquier nodo cliente en la red mesh global tiene un tamaño de **10 bytes (80 bits)**:

```
┌───────────────┬───────────────┬───────────────┬───────────────────────────────┐
│  ASN (2B)     │  Zona (2B)    │  Torre (2B)   │  UUID Cliente / Pseudo-IP (4B)│
└───────────────┴───────────────┴───────────────┴───────────────────────────────┘
```

* **ASN (Autonomous System Number) - 2 Bytes (16 bits):** Identifica el sistema autónomo o red federada independiente ($0 - 65,535$).
* **Zona - 2 Bytes (16 bits):** Subdivisión geográfica o lógica dentro del ASN ($0 - 65,535$).
* **Torre - 2 Bytes (16 bits):** Identifica la torre repetidora o router concentrador local ($0 - 65,535$).
* **UUID Cliente / Pseudo-IP - 4 Bytes (32 bits):** Identificador único del dispositivo cliente (pudiendo mapear directamente una dirección IPv4 privada o UUID de hardware).

---

## 2. Tipos de Cabeceras e Impacto en MTU (SX1280)

El chip de radio LoRa SX1280 tiene una carga útil (payload) física máxima de **253 bytes**. Para maximizar el ancho de banda útil, el protocolo implementa dos formatos de cabecera dinámicos:

### A. Cabecera Global (Ruteo Inter-Zona/Torre) - 21 Bytes
Se utiliza cuando el paquete viaja entre distintos nodos a través de torres o zonas de red.

| Campo | Tamaño | Descripción |
|---|---|---|
| **Control / Tipo** | 1 Byte | Define el tipo de servicio (Chat, Web Proxy, Ping, etc.) |
| **Dirección Destino** | 10 Bytes | `ASN (2B) + Zona (2B) + Torre (2B) + UUID (4B)` |
| **Dirección Origen** | 10 Bytes | `ASN (2B) + Zona (2B) + Torre (2B) + UUID (4B)` |

* **Espacio útil para datos (Payload):** **232 Bytes**

---

### B. Cabecera Local Optimizada (Atajo en la misma Torre) - 9 Bytes
Cuando el paquete viaja entre dispositivos que están bajo la cobertura de la **misma torre local**, se asume implícitamente que `ASN = 0`, `Zona = 0` y `Torre = 0` (marcador local). Esto permite omitir 12 bytes redundantes de la cabecera.

| Campo | Tamaño | Descripción |
|---|---|---|
| **Control / Tipo** | 1 Byte | Tipo de servicio local (el bit de flag indica formato comprimido) |
| **UUID Destino** | 4 Bytes | Dirección de 4 bytes del cliente receptor |
| **UUID Origen** | 4 Bytes | Dirección de 4 bytes del cliente emisor |

* **Espacio útil para datos (Payload):** **244 Bytes**
* **Beneficios:** Mayor tasa de transferencia, menor tiempo en el aire (*Time-on-Air*), menos colisiones por interferencia y menor consumo de batería en el Cyberdeck.

---

## 3. Capas de Enrutamiento

```mermaid
graph TD
    ClientA[Cliente Zona 1, Torre A] <-->|cabecera 9B local| TowerA[Torre Concentradora A]
    TowerA <-->|cabecera 21B pseudo-OSPF| BorderRouter1[Router Frontera Zona 1]
    BorderRouter1 <-->|cabecera 21B pseudo-BGP| BorderRouter2[Router Frontera Zona 2]
    BorderRouter2 <-->|cabecera 21B pseudo-OSPF| TowerB[Torre Concentradora B]
    TowerB <-->|cabecera 9B local| ClientB[Cliente Zona 2, Torre B]
```

### Nivel 1: Pseudo-BGP (Inter-Zona / Rutas ASN)
* **Objetivo:** Enrutar paquetes entre sistemas autónomos alejados (los primeros 2 bytes de la dirección: `ASN`).
* **Lógica:** Los routers de frontera sólo leen los primeros 2 bytes del destino. Tienen tablas de rutas pequeñas indexadas con hasta 65k redes autónomas, indicando qué salto vecino (*next-hop*) lleva a cada red.
* **Consumo de memoria:** Una tabla completa de ruteo pseudo-BGP en el peor de los casos teóricos ocupa aproximadamente **256 KB** de RAM, siendo perfectamente viable para correr en los routers de la red mesh basados en ESP32-S3 o SBCs.

### Nivel 2: Pseudo-OSPF / Link-State (Intra-Zona)
* **Objetivo:** Distribuir el paquete dentro de la zona de destino hasta alcanzar la `Torre` y el `Cliente` específicos.
* **Lógica:** Los routers internos de la zona usan protocolos de estado de enlace (similar a OSPF) o vectores de distancia simplificados para mantener un mapa de las torres repetidoras activas dentro de su área.

---

## 4. Integración del Proxy Gateway (Traducción Web)

El **SBC Proxy** actúa como un nodo concentrador que conecta la red mesh con el internet IPv4 real.

### Flujo de una petición Web:

1. **El Cliente (ESP32) inicia la petición:**
   * El navegador requiere la noticia `http://1.1.1.1/noticias`.
   * Envía un paquete mesh con **Tipo = `0x05` (Proxy Request)**.
   * **Destino:** Dirección de 10 bytes del Gateway SBC (`ASN-Zona-Torre` del SBC + `UUID 0x00000000` de servicio del Gateway).
   * **Cuerpo del Paquete (Payload):** Contiene la IP IPv4 real de destino (`0x01010101` para `1.1.1.1`) y la ruta solicitada.

2. **Procesamiento en el SBC (Gateway):**
   * El SBC recibe el paquete mesh. Al leer el tipo de control `0x05`, sabe que debe actuar como traductor.
   * Realiza la llamada HTTP real hacia internet.
   * Procesa la respuesta (eliminando anuncios, JavaScript y formateando a HTML/CSS retro).

3. **Retorno de datos:**
   * El SBC empaqueta la respuesta limpia en fragmentos.
   * Envía los paquetes de vuelta con **Tipo = `0x06` (Proxy Response)** dirigidos a la dirección de 10 bytes del cliente de origen (`ASN-Zona-Torre-UUID`) que solicitó la página.
si un usuario quiere usar proxy en la misma torre igual se ahorran bytes pro que no ocupa indicar asn,zona y posiblemente ni torre si usamos todo eso el abe que v asi mismo el concentrador y solo ocupa los 4bytes del pseudip del cliente y los 4bytes del ip real ya en su payload las peticionespodemso crear algun mecansimo aun mas de abstraccion en el payload para el proxy.por ejemplo para lo de get post, respuestas errores pro ejemplo codugo de error asi ahorramso bytes aunqeu nos robamos o peeedemso 2 del payload asi por ejemplo si queiren ver una rss y se necesita uan peticion get no manarfemos get en el payload o el msgpack  o no se si sea eficneet ele msgpack o cone so sea sufciente 