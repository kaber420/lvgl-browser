# Plan: Fase 2 - HTTPS/TLS para el navegador retro ESP32

Objetivo: que el navegador pueda cargar paginas via `https://`, que es el
estandar actual. La mayoria de sitios modernos rechazan HTTP plano.

## Estado actual del codigo

- `browser.cpp:33-59` (`parse_url`): solo acepta `scheme == "http"`.
  Rechaza `https://` explicitamente en la linea 39.
- `browser.cpp:121-198` (`http_get`): usa `WiFiClient` (TCP plano).
  Linea 124: `if (u.scheme != "http") return false;`.
- `browser.cpp:92-118` (`read_head`): toma `WiFiClient &client`.
  `WiFiClientSecure` hereda de `WiFiClient`, asi que funciona sin cambios.
- `browser.cpp:224` (`HttpFetcher::start`): task stack de 12288 bytes.
  TLS necesita ~16-20KB de stack para el handshake.
- `platformio.ini`: no incluye `WiFiClientSecure` como dependencia explicita
  (ya viene en el core de ESP32 Arduino).

## Diseno

### 1. Aceptar https en parse_url

Cambiar la validacion en `parse_url`:

```cpp
// ANTES:
if (scheme != "http") return false;

// DESPUES:
if (scheme != "http" && scheme != "https") return false;
out.scheme = scheme;
```

Asignar puerto por defecto segun scheme:

```cpp
if (colon != std::string::npos) {
    out.host = hostport.substr(0, colon);
    out.port = hostport.substr(colon + 1);
} else {
    out.host = hostport;
    out.port = (scheme == "https") ? "443" : "80";
}
```

### 2. Soporte TLS en http_get

Usar template para evitar duplicar la logica de conexion:

```cpp
#include <WiFiClientSecure.h>

// Logica de conexion extraida a template
template<typename ClientType>
static bool http_get_client(ClientType &client, Url &u, const std::string &final_url,
                            std::string &body, int &code) {
    if (!client.connect(u.host.c_str(), (uint16_t)atoi(u.port.c_str())))
        return false;
    client.setTimeout(10);

    std::string req = "GET " + u.path + " HTTP/1.1\r\nHost: " + u.host;
    if ((u.scheme == "http" && u.port != "80") ||
        (u.scheme == "https" && u.port != "443"))
        req += ":" + u.port;
    req += "\r\nUser-Agent: " + std::string(g_ua) +
           "\r\nAccept: text/html,text/plain\r\nConnection: close\r\n\r\n";
    client.print(req.c_str());

    // ... read_head, redirects, body read (igual que ahora) ...
}

bool http_get(const std::string &url, std::string &body, int &code, std::string &final_url) {
    Url u;
    if (!parse_url(url, u)) return false;
    if (u.scheme != "http" && u.scheme != "https") return false;
    final_url = url;
    body.clear();

    for (int attempt = 0; attempt < 5; attempt++) {
        if (u.scheme == "https") {
            WiFiClientSecure client;
            client.setInsecure();  // Sin verificacion de cert (testing)
            // client.setCACert(root_ca);  // Produccion
            if (!http_get_client(client, u, final_url, body, code)) return false;
        } else {
            WiFiClient client;
            if (!http_get_client(client, u, final_url, body, code)) return false;
        }
        // ... redirect handling ...
    }
    return false;
}
```

### 3. Modos SSL (config.h)

```cpp
// Modo SSL: 0=insecure, 1=fingerprint, 2=CA cert
#define SSL_MODE 0

// Para modo 1 (fingerprint):
// const uint8_t fingerprint[] = { 0xAA, 0xBB, ... };
// client.setFingerprint(fingerprint);

// Para modo 2 (CA cert):
// const char root_ca[] PROGMEM = "-----BEGIN CERTIFICATE-----\n...";
// client.setCACert(root_ca);
```

En laSD, `wifi.txt` podria tener:
```
ssid=MiRed
pass=Clave
url=https://example.com/
ssl_mode=0
```

### 4. Manejo de redirects HTTP->HTTPS

Muchos sitios redirigen de HTTP a HTTPS. El redirect handler ya funciona
porque `resolve_url` preserva el scheme. Solo hay que asegurarse de que
el loop de redirects acepte ambos schemes.

### 5. Aumentar task stack para TLS

```cpp
// ANTES:
xTaskCreatePinnedToCore(task, "http", 12288, this, 1, NULL, 1);

// DESPUES:
xTaskCreatePinnedToCore(task, "http", 20480, this, 1, NULL, 1);
```

TLS handshake necesita ~16KB de stack. Con 20KB hay margen.

### 6. Buffer de respuesta

El body maximo ya es 300KB (linea 175/179/191). Esto no cambia.
TLS no afecta el tamano maximo del body, solo la velocidad de transferencia.

### 7. Headers de redireccion

En `read_head`, el header `Location:` puede devolver URLs con `https://`.
Ya funciona porque `resolve_url` maneja cualquier scheme.

### 8. User-Agent

Mantener el UA retro "MSIE 5.5 / Windows 98". Algunos sitios podrian
rechazarlo, pero es coherente con el espiritu del proyecto.

## Pasos de implementacion

### 1. browser.cpp: parse_url

- Cambiar validacion de scheme para aceptar `https`
- Asignar puerto 443 por defecto para https
- Actualizar `resolve_url` para que el puerto por defecto sea "443" en https

### 2. browser.cpp: http_get

- Añadir `#include <WiFiClientSecure.h>`
- Extraer logica de conexion a template `http_get_client<ClientType>`
- En `http_get`: crear `WiFiClientSecure` con `setInsecure()` para https,
  `WiFiClient` para http
- Actualizar Host header para no incluir puerto 443 (es el default)

### 3. browser.cpp: HttpFetcher

- Aumentar task stack de 12288 a 20480

### 4. config.h

- Añadir `#define SSL_MODE 0` (insecure por defecto)
- Documentar modos SSL

### 5. main.cpp

- Leer `ssl_mode` de wifi.txt si existe

### 6. platformio.ini

- No necesita cambios: `WiFiClientSecure` ya viene en el core de ESP32
  Arduino. No es una libreria externa.

## Verificacion

- `pio run` compila sin warnings
- Flashear y probar:
  - `http://example.com/` sigue funcionando
  - `https://example.com/` carga correctamente
  - `https://info.cern.ch/` (el primer sitio web, ahora en HTTPS)
  - Redirect HTTP -> HTTPS funciona (probando con un sitio que redirija)
  - La barra de direcciones muestra la URL final despues de redirects
  - El scroll y la UI no se congelan durante el handshake TLS (~2-5s)

## Riesgos / notas

- **Handshake TLS**: dura 2-5 segundos. La UI sigue respondiendo porque
  el fetcher corre en background task, pero el status mostrara "Cargando..."
  durante ese tiempo.
- **Memoria**: TLS handshake usa ~20KB de RAM adicional. Con PSRAM no hay
  problema. Sin PSRAM podria ser problematico.
- **Certificados**: `setInsecure()` no verifica certificados. Para
  produccion, usar `setCACert()` con el certificado CA raiz (Let's Encrypt
  etc.). Esto requiere almacenar el cert en flash o SD.
- **Algunos sitios**: rechazan UA retro o no soportan TLS 1.2. El ESP32-S3
  soporta TLS 1.0, 1.1 y 1.2.
- **Compresion gzip**: algunos servidores envian body comprimido con
  `Content-Encoding: gzip`. Actualmente no se soporta. Se podria añadir
  con zlib (ya disponible en ESP32).
