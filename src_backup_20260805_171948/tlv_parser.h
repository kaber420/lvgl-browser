#pragma once

#include <Arduino.h>
#include <lvgl.h>
#include <vector>

#include <functional>
#include <string>

// El transcodificador C++ de Alternet.
// Recibe un array de bytes crudos enviados por la radio y los convierte
// mágicamente en objetos LVGL en la pantalla.
class TlvParser {
public:
    // Parsea el array TLV y dibuja directamente los widgets como hijos de `parent_obj`
    static void parse_and_render(const uint8_t* payload, size_t len, lv_obj_t* parent_obj,
                                 std::function<void(lv_obj_t*, const std::string&, const std::string&)> on_input_created = nullptr);
    
private:
    // Función auxiliar para leer 2 bytes (Big-Endian)
    static uint16_t read_u16(const uint8_t* data, size_t offset);
};
