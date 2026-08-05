# Mecanismos de Acceso al Canal para Transporte TLVGL

## Contexto

El payload TLVGL es agnóstico al transporte. Sin embargo, cuando se usa sobre radio
(LoRa, FLRC, ESP-NOW) hay que resolver cómo varios nodos comparten el mismo canal
sin colisionar. Este documento describe los mecanismos disponibles.

---

## Mecanismos de Hardware del SX1280

El chip SX1280 (2.4GHz, usado con FLRC y LoRa 2.4GHz) implementa varios mecanismos
directamente en hardware — sin código extra en el MCU:

| Mecanismo | Qué hace | Modo disponible |
|---|---|---|
| **CAD** (Channel Activity Detection) | Detecta si hay señal LoRa activa en el canal en ~1ms, mínimo consumo | LoRa |
| **RSSI** | Mide potencia de señal en tiempo real | Todos |
| **Preamble IRQ** | Interrumpe al MCU al detectar solo el preámbulo — antes de recibir el paquete completo | LoRa, GFSK |
| **Sync Word** | Filtra en hardware paquetes de otras redes, solo pasa los del tuyo | Todos |
| **CRC** | Verificación de errores automática | Todos |
| **FHSS** | Frequency Hopping — cambia de frecuencia automáticamente según tabla programada | LoRa, GFSK |
| **Sleep Timer** | El chip se despierta solo en el momento programado | Todos |

---

## Protocolos de Acceso al Canal

### CSMA con CAD (Carrier Sense Multiple Access)

El más directo. Antes de transmitir, el nodo pregunta al SX1280 si el canal está libre:

```
¿Quiero transmitir?
       ↓
   SX1280 CAD (~1ms)
       ↓
  ¿Canal libre? ── SÍ ──→ Transmito
       │
      NO
       │
  Espero tiempo aleatorio → repito CAD
```

```cpp
// Con RadioLib
if (radio.scanChannel() == RADIOLIB_LORA_DETECTED) {
    // ocupado → esperar
} else {
    radio.transmit(tlvgl_payload);
}
```

✅ Simple, ya implementado en RadioLib  
✅ El hardware hace la detección, no el software  
⚠️ Eficiencia cae con muchos nodos simultáneos  

---

### Slotted ALOHA

El tiempo se divide en slots fijos. Los nodos solo pueden empezar a transmitir
al inicio de un slot. Si hay colisión, reintenta en un slot aleatorio posterior.
**Es el mecanismo que usa LoRaWAN.**

```
|──slot──|──slot──|──slot──|──slot──|──slot──|
          [Nodo A]
                   [Nodo B]
          [Nodo C]           ← colisión con A → reintenta slot aleatorio
                              [Nodo C]
```

✅ Extremadamente simple de implementar  
✅ No requiere hardware especial de detección  
✅ LoRaWAN lo usa y está probado con millones de dispositivos  
⚠️ Eficiencia máxima teórica: ~36.8% del canal  
⚠️ Para TLVGL: suficiente dado que los requests son pequeños e infrecuentes  

---

### TDMA (Time Division Multiple Access)

Cada nodo tiene un slot de tiempo asignado. No hay colisiones por diseño.
El Sleep Timer del SX1280 permite despertar exactamente en el slot correcto
sin mantener el MCU activo.

```
|──Nodo A──|──Nodo B──|──Nodo C──|──Gateway──|──Nodo A──|...
```

✅ Cero colisiones, determinístico  
✅ Latencia predecible  
✅ Sleep Timer del SX1280 hace el scheduling en hardware  
⚠️ Requiere sincronización de tiempo entre todos los nodos  
⚠️ Slots fijos → desperdicio si un nodo no tiene datos  

---

### FHSS (Frequency Hopping Spread Spectrum)

En lugar de gestionar cuándo habla cada nodo, gestiona en qué frecuencia.
El SX1280 ejecuta el salto de frecuencia automáticamente según una tabla programada.

```
t=0ms:  todos en F1 (2.400 GHz)
t=10ms: todos saltan a F3 (2.440 GHz)  ← automático en hardware
t=20ms: todos saltan a F7 (2.470 GHz)
...
```

Redes distintas usan secuencias de salto distintas → coexisten sin interferirse:

```
Red A: F1→F3→F7→F2→F5...
Red B: F4→F6→F1→F8→F3...
                ↑
         coincidencia ocasional → muy baja probabilidad
```

✅ Inmune a interferencias de otras redes  
✅ El SX1280 hace el salto automáticamente, sin código extra  
✅ Permite múltiples gateways TLVGL en la misma zona geográfica  
⚠️ Todos los nodos de una red deben estar sincronizados en la secuencia  

---

### CAD + FHSS (combinación recomendada para densidad alta)

La combinación más robusta. Cada mecanismo resuelve un problema diferente:

```
FHSS  →  protege contra OTRAS redes (inter-red)
CAD   →  protege contra tu PROPIA red (intra-red)
```

Flujo:
```
t=0ms:   Todos saltan a F1 (FHSS automático del SX1280)
              ↓
         Nodo quiere transmitir
              ↓
         SX1280 CAD en F1
              ├── LIBRE  → transmite payload TLVGL
              └── OCUPADO → espera, reintenta
              ↓
t=10ms:  Todos saltan a F2 (FHSS automático)
         repite...
```

Lo que hace el hardware vs el software:

| Tarea | Lo hace |
|---|---|
| Saltar de frecuencia en cada slot | SX1280 automático |
| Detectar si el canal está libre | SX1280 CAD hardware |
| Decidir si transmitir o esperar | Tu código (~5 líneas) |
| Fragmentar el payload TLVGL | Adaptador de transporte |
| Producir el payload TLVGL | `tlvgl_compiler.py` — no cambia |

✅ Máxima robustez sin protocolo externo  
✅ Escala bien con múltiples gateways en la misma zona  
✅ Todo el mecanismo crítico en hardware  

---

## Comparativa para TLVGL

| Mecanismo | Colisiones | Complejidad | Múltiples redes | Recomendado para |
|---|---|---|---|---|
| Slotted ALOHA | Bajas (tráfico ligero) | Mínima | No | Red única, pocos nodos, LoRaWAN |
| CAD-CSMA | Muy bajas | Baja | No | Red única, RadioLib |
| TDMA | Cero | Media (sync) | No | Latencia predecible, nodos fijos |
| FHSS | Bajas (inter-red) | Media (tabla) | **Sí** | Varias redes en misma zona |
| **CAD + FHSS** | Mínimas | Media | **Sí** | Alta densidad, múltiples gateways |

---

## Relación con los Transportes del Proyecto

| Transporte | MAC incluido | Mecanismo |
|---|---|---|
| ESP-NOW | ✅ sí | CSMA/CA en hardware 802.11 |
| WiFi TCP | ✅ sí | CSMA/CA en hardware 802.11 |
| LoRaWAN | ✅ sí | Slotted ALOHA |
| MeshCore | ✅ sí | Propio (basado en LoRa) |
| Meshtastic | ✅ sí | Propio con slot scheduling |
| SX1280 bare + RadioLib | ⚙️ elige tú | CAD-CSMA, FHSS, TDMA o combinación |

Para los transportes con MAC incluido: **cero trabajo**. Solo encapsulas el payload TLVGL.  
Para SX1280 bare: usas las funciones de hardware descritas en este documento.

---

## Futuro

Implementaciones de MAC más avanzadas cuando el proyecto escale:

- [ ] TDMA custom con Sleep Timer del SX1280 — para latencia predecible garantizada
- [ ] CAD + FHSS propio — para alta densidad de nodos y múltiples gateways en zona
- [ ] OFDMA — si se migra a hardware que lo soporte (WiFi 6 / 802.11ax)

> El payload TLVGL no cambia en ningún caso.
> Solo se escribe un nuevo adaptador de transporte — el compilador, servidor y parser del ESP32 permanecen intactos.
