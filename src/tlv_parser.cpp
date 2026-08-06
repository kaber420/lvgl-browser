#include "tlv_parser.h"
#include <string>

// Tipos Absolutos Definidos en Alternet TLV
#define TYPE_ABS_PAGE  0x10
#define TYPE_ABS_TEXT  0x11
#define TYPE_ABS_LINK  0x12
#define TYPE_ABS_INPUT 0x13
#define TYPE_ABS_IMAGE 0x14
#define TYPE_ABS_PANEL 0x15

uint16_t TlvParser::read_u16(const uint8_t* data, size_t offset) {
    return (data[offset] << 8) | data[offset + 1];
}

void TlvParser::parse_and_render(const uint8_t* payload, size_t len, lv_obj_t* parent_obj,
                                 std::function<void(lv_obj_t*, const std::string&, const std::string&)> on_input_created) {
    size_t offset = 0;
    
    // Asegurarnos que el contenedor principal permita scrolling y posicionado libre
    lv_obj_remove_flag(parent_obj, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scrollbar_mode(parent_obj, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_layout(parent_obj, 0); // Desactivar cualquier Flexbox previo
    
    uint16_t max_bottom = 0; // Para ajustar la altura al final
    
    while (offset < len) {
        uint8_t type = payload[offset++];
        
        if (offset + 2 > len) break; 
        uint16_t length = read_u16(payload, offset);
        offset += 2;
        
        if (offset + length > len) break; 
        const uint8_t* value = payload + offset;
        offset += length;
        
        // Coordenadas absolutas
        uint16_t x = 0, y = 0, w = 0, h = 0;
        
        switch (type) {
            case TYPE_ABS_PANEL: {
                if (length >= 10) {
                    x = read_u16(value, 0);
                    y = read_u16(value, 2);
                    w = read_u16(value, 4);
                    h = read_u16(value, 6);
                    uint16_t color = read_u16(value, 8);
                    
                    lv_obj_t* panel = lv_obj_create(parent_obj);
                    lv_obj_set_pos(panel, x, y);
                    lv_obj_set_size(panel, w, h);
                    
                    // Convertir el RGB565 recibido al color nativo de LVGL usando RGB888
                    uint8_t r = (color >> 11) & 0x1F;
                    uint8_t g = (color >> 5) & 0x3F;
                    uint8_t b = color & 0x1F;
                    uint32_t rgb888 = ((r * 255 / 31) << 16) | ((g * 255 / 63) << 8) | (b * 255 / 31);
                    lv_color_t lv_c = lv_color_hex(rgb888);
                    
                    // lv_obj_set_style_bg_color(panel, lv_c, 0);
                    // lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
                    lv_obj_set_style_radius(panel, 8, 0); // Bordes redondeados para estilo Bento
                    lv_obj_set_style_border_width(panel, 0, 0);
                    
                    if (y + h > max_bottom) max_bottom = y + h;
                }
                break;
            }
            case TYPE_ABS_TEXT: {
                if (length >= 9) {
                    x = read_u16(value, 0);
                    y = read_u16(value, 2);
                    w = read_u16(value, 4);
                    h = read_u16(value, 6);
                    // uint8_t style_byte = value[8]; // Omitido por ahora
                    std::string text_str((const char*)(value + 9), length - 9);
                    
                    lv_obj_t* label = lv_label_create(parent_obj);
                    lv_label_set_text(label, text_str.c_str());
                    lv_obj_set_pos(label, x, y);
                    lv_obj_set_size(label, w, h);
                    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
                    lv_obj_set_style_text_color(label, lv_color_hex(0x003366), 0);
                    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0); // Garantiza íconos de FontAwesome
                    
                    if (y + h > max_bottom) max_bottom = y + h;
                }
                break;
            }
            case TYPE_ABS_LINK: {
                if (length >= 9) {
                    x = read_u16(value, 0);
                    y = read_u16(value, 2);
                    w = read_u16(value, 4);
                    h = read_u16(value, 6);
                    // uint8_t link_id = value[8];
                    std::string text_str((const char*)(value + 9), length - 9);
                    
                    lv_obj_t* btn = lv_btn_create(parent_obj);
                    lv_obj_set_pos(btn, x, y);
                    lv_obj_set_size(btn, w, h);
                    lv_obj_set_style_radius(btn, 6, 0);
                    lv_obj_set_style_bg_color(btn, lv_color_hex(0xFFFFFF), 0);
                    lv_obj_set_style_border_color(btn, lv_color_hex(0x003366), 0);
                    lv_obj_set_style_border_width(btn, 2, 0);
                    
                    lv_obj_t* label = lv_label_create(btn);
                    lv_label_set_text(label, text_str.c_str());
                    lv_obj_set_style_text_color(label, lv_color_hex(0x003366), 0);
                    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
                    lv_obj_center(label);
                    
                    if (y + h > max_bottom) max_bottom = y + h;
                }
                break;
            }
            case TYPE_ABS_INPUT: {
                if (length >= 8) {
                    x = read_u16(value, 0);
                    y = read_u16(value, 2);
                    w = read_u16(value, 4);
                    h = read_u16(value, 6);
                    
                    std::string payload_str((const char*)(value + 8), length - 8);
                    size_t first_null = payload_str.find('\0');
                    size_t second_null = payload_str.find('\0', first_null + 1);
                    
                    std::string action = "";
                    std::string param = "";
                    std::string placeholder = "";
                    
                    if (first_null != std::string::npos && second_null != std::string::npos) {
                        action = payload_str.substr(0, first_null);
                        param = payload_str.substr(first_null + 1, second_null - first_null - 1);
                        placeholder = payload_str.substr(second_null + 1);
                    }
                    
                    lv_obj_t* ta = lv_textarea_create(parent_obj);
                    lv_textarea_set_one_line(ta, true);
                    lv_textarea_set_placeholder_text(ta, placeholder.c_str());
                    lv_obj_set_pos(ta, x, y);
                    lv_obj_set_size(ta, w, h);
                    lv_obj_set_style_text_font(ta, &lv_font_montserrat_14, 0);
                    
                    if (y + h > max_bottom) max_bottom = y + h;
                    
                    if (on_input_created) {
                        on_input_created(ta, action, param);
                    }
                }
                break;
            }
        }
    }
    
    // Ajustar altura del contenedor para permitir el scroll
    if (max_bottom > 0) {
        lv_obj_set_height(parent_obj, max_bottom + 50); // 50px de padding inferior
    }
}
