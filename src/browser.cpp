#include "browser.h"

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

#if USE_SD
#include <SPI.h>
#include <SD.h>
#include <SD_MMC.h>
#endif

#define TOP_H       40
#define BOTTOM_H    22
#define CONTENT_PAD 8
#define DESKTOP_W   980
#define CONTENT_W   (DESKTOP_W - CONTENT_PAD * 2)
static const char g_ua[] = "Mozilla/4.0 (compatible; MSIE 5.5; Windows 98; Win 9x 4.90)";

static bool is_dark(uint32_t rgb) {
    uint8_t r = (rgb >> 16) & 0xFF;
    uint8_t g = (rgb >> 8)  & 0xFF;
    uint8_t b =  rgb        & 0xFF;
    return (0.299f * r + 0.587f * g + 0.114f * b) < 128.0f;
}

// ---------------------------------------------------------------------------
// URL helpers
// ---------------------------------------------------------------------------

std::string url_encode(const std::string &value) {
    std::string escaped;
    escaped.reserve(value.length());
    for (char c : value) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            escaped += c;
        } else {
            char buf[4];
            snprintf(buf, sizeof(buf), "%%%02X", (unsigned char)c);
            escaped += buf;
        }
    }
    return escaped;
}

bool parse_url(const std::string &u, Url &out) {
    size_t sp = u.find("://");
    if (sp == std::string::npos) return false;
    std::string scheme = u.substr(0, sp);
    for (auto &c : scheme)
        if (c >= 'A' && c <= 'Z') c += 32;
    if (scheme != "http" && scheme != "https") return false;
    out.scheme = scheme;

    std::string rest = u.substr(sp + 3);
    size_t slash = rest.find('/');
    std::string hostport = slash == std::string::npos ? rest : rest.substr(0, slash);
    out.path = slash == std::string::npos ? "/" : rest.substr(slash);
    if (out.path.empty()) out.path = "/";

    size_t colon = hostport.find(':');
    if (colon != std::string::npos) {
        out.host = hostport.substr(0, colon);
        out.port = hostport.substr(colon + 1);
    } else {
        out.host = hostport;
        out.port = (scheme == "https") ? "443" : "80";
    }
    for (auto &c : out.host)
        if (c >= 'A' && c <= 'Z') c += 32;
    if (out.host.empty()) return false;
    return true;
}

std::string host_of(const std::string &url) {
    Url u;
    if (!parse_url(url, u)) return url;
    return u.host;
}

std::string resolve_url(const std::string &base, const std::string &ref) {
    if (ref.empty()) return base;
    size_t hash = ref.find('#');
    std::string r = hash == std::string::npos ? ref : ref.substr(0, hash);
    if (r.empty()) return base;
    if (r.find("://") != std::string::npos) return r;

    Url bu;
    if (!parse_url(base, bu)) return r;
    std::string hp = bu.scheme + "://" + bu.host + (bu.port != "80" ? ":" + bu.port : "");

    if (r.size() >= 2 && r[0] == '/' && r[1] == '/') return bu.scheme + ":" + r;  // protocol relative
    if (r[0] == '/') return hp + r;

    std::string path = bu.path;
    size_t last = path.find_last_of('/');
    std::string dir = (last == std::string::npos) ? "/" : path.substr(0, last + 1);
    return hp + dir + r;
}

// ---------------------------------------------------------------------------
// HTTP
// ---------------------------------------------------------------------------



// IP Del Servidor Python (Ajusta esta IP a la de tu computadora local)
#define GATEWAY_IP "192.168.66.254"
#define GATEWAY_PORT 8766

bool http_get(const std::string &url, std::string &body, int &code, std::string &final_url) {
    Serial.printf("[http_get] Conectando a GATEWAY TCP %s:%d para URL: %s\n", GATEWAY_IP, GATEWAY_PORT, url.c_str());
    final_url = url;
    body.clear();

    WiFiClient client;
    if (!client.connect(GATEWAY_IP, GATEWAY_PORT)) {
        Serial.println("[http_get] Error: No se pudo conectar al Gateway");
        return false;
    }

    client.print(url.c_str());
    client.print("\n");

    uint8_t len_buf[4];
    size_t read_bytes = 0;
    uint32_t start_wait = millis();
    
    // Bucle robusto de espera (hasta 20 segundos)
    while (read_bytes < 4 && millis() - start_wait < 20000) {
        if (client.available()) {
            len_buf[read_bytes++] = client.read();
        } else {
            delay(10);
        }
    }

    if (read_bytes != 4) {
        Serial.println("[http_get] Error leyendo cabecera de longitud (Timeout)");
        client.stop();
        return false;
    }

    uint32_t payload_len = (len_buf[0] << 24) | (len_buf[1] << 16) | (len_buf[2] << 8) | len_buf[3];
    Serial.printf("[http_get] Esperando %u bytes del Gateway...\n", payload_len);

    if (payload_len == 0 || payload_len > 500000) {
        client.stop();
        return false;
    }

    body.reserve(payload_len);
    uint32_t received = 0;
    uint32_t receive_start = millis();
    
    // Leer todo el payload (mantener leyendo si hay bytes disponibles, incluso si connected() = false)
    while (received < payload_len && millis() - receive_start < 15000) {
        if (client.available()) {
            body.push_back(client.read());
            received++;
        } else if (!client.connected()) {
            // Si el servidor cerró y ya no hay bytes disponibles, salir
            break;
        } else {
            delay(2);
        }
    }

    client.stop();
    code = 200;
    Serial.printf("[http_get] Recepcion completada: %u de %u bytes\n", received, payload_len);
    
    if (received != payload_len) {
        Serial.println("[http_get] Advertencia: Payload truncado.");
        return false;
    }
    
    return true;
}

// ---------------------------------------------------------------------------
// HttpFetcher (background task)
// ---------------------------------------------------------------------------

void HttpFetcher::task(void *arg) {
    HttpFetcher *self = (HttpFetcher *)arg;
    self->run();
    vTaskDelete(NULL);
}

void HttpFetcher::run() {
    ok_ = http_get(url_, body_, code_, final_url_);
    done_.store(true, std::memory_order_release);
}

bool HttpFetcher::start(const std::string &url) {
    if (working_.load()) return false;
    url_ = url;
    ok_ = false;
    code_ = 0;
    body_.clear();
    final_url_.clear();
    done_.store(false, std::memory_order_relaxed);
    working_.store(true, std::memory_order_release);
    if (xTaskCreatePinnedToCore(task, "http", 20480, this, 1, NULL, 1) != pdPASS) {
        working_.store(false);
        return false;
    }
    return true;
}

bool HttpFetcher::result(std::string &body, int &code, std::string &final_url, bool &ok) {
    if (!done_.load(std::memory_order_acquire)) return false;
    body = body_;
    code = code_;
    final_url = final_url_;
    ok = ok_;
    return true;
}

void HttpFetcher::reset() {
    working_.store(false, std::memory_order_release);
    done_.store(false, std::memory_order_relaxed);
    body_.clear();
    final_url_.clear();
    url_.clear();
    code_ = 0;
    ok_ = false;
}

// ---------------------------------------------------------------------------
// Browser
// ---------------------------------------------------------------------------

void Browser::set_addr(const std::string &s) { lv_textarea_set_text(url_textarea_, s.c_str()); }
void Browser::set_status(const std::string &s) { lv_label_set_text(status_, s.c_str()); }

void Browser::begin(lv_obj_t *screen) {
    lv_obj_set_style_bg_color(screen, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_set_size(bar, 320, TOP_H);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bar, 2, 0);
    lv_obj_set_style_border_color(bar, lv_color_hex(0x003366), 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);

    auto make_btn = [&](int x, const char *t, lv_event_cb_t cb) {
        lv_obj_t *b = lv_button_create(bar);
        lv_obj_set_pos(b, x, 2);
        lv_obj_set_size(b, 36, 36);
        lv_obj_set_style_pad_all(b, 0, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_border_color(b, lv_color_hex(0x003366), 0);
        lv_obj_set_style_border_width(b, 2, 0);
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, this);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, t);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0x003366), 0);
        lv_obj_center(l);
    };
    make_btn(2, "<", back_cb);
    make_btn(40, ">", fwd_cb);
    make_btn(78, "R", reload_cb);

    opt_dropdown_ = lv_dropdown_create(bar);
    lv_dropdown_set_options(opt_dropdown_, "Opciones\nAcerca de");
    lv_obj_set_pos(opt_dropdown_, 118, 4);
    lv_obj_set_size(opt_dropdown_, 90, 32);
    lv_obj_set_style_text_font(opt_dropdown_, &lv_font_montserrat_14, 0);
    lv_obj_set_style_bg_color(opt_dropdown_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_color(opt_dropdown_, lv_color_hex(0x003366), 0);
    lv_obj_set_style_border_color(opt_dropdown_, lv_color_hex(0x003366), 0);
    lv_obj_set_style_border_width(opt_dropdown_, 2, 0);
    lv_obj_add_event_cb(opt_dropdown_, opt_dropdown_cb, LV_EVENT_VALUE_CHANGED, this);

    url_textarea_ = lv_textarea_create(bar);
    lv_obj_set_pos(url_textarea_, 212, 4);
    lv_obj_set_size(url_textarea_, 100, 32);
    lv_textarea_set_one_line(url_textarea_, true);
    lv_obj_set_style_text_font(url_textarea_, &lv_font_montserrat_14, 0);
    lv_obj_set_style_bg_color(url_textarea_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_color(url_textarea_, lv_color_hex(0x003366), 0);
    lv_obj_set_style_border_color(url_textarea_, lv_color_hex(0x003366), 0);
    lv_obj_set_style_border_width(url_textarea_, 2, 0);
    lv_obj_add_event_cb(url_textarea_, ta_event_cb, LV_EVENT_ALL, this);
    set_addr("");
    
    keyboard_ = lv_keyboard_create(screen);
    lv_keyboard_set_textarea(keyboard_, url_textarea_);
    lv_obj_add_flag(keyboard_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(keyboard_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(keyboard_, lv_color_hex(0xFFFFFF), LV_PART_ITEMS);
    lv_obj_set_style_text_color(keyboard_, lv_color_hex(0x003366), LV_PART_ITEMS);
    lv_obj_add_event_cb(keyboard_, kb_event_cb, LV_EVENT_READY, this);
    lv_obj_add_event_cb(keyboard_, kb_event_cb, LV_EVENT_CANCEL, this);

    viewport_ = lv_obj_create(screen);
    lv_obj_set_pos(viewport_, 0, TOP_H);
    lv_obj_set_size(viewport_, 320, 480 - TOP_H - BOTTOM_H);
    lv_obj_set_style_bg_color(viewport_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(viewport_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(viewport_, 0, 0);
    lv_obj_set_style_pad_all(viewport_, 0, 0);
    lv_obj_set_scroll_dir(viewport_, LV_DIR_ALL);

    content_ = lv_obj_create(viewport_);
    lv_obj_set_pos(content_, 0, 0);
    lv_obj_set_size(content_, 320, 1000); // Dar un height inicial seguro
    lv_obj_set_style_bg_color(content_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(content_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(content_, 0, 0);
    lv_obj_set_style_pad_all(content_, 2, 0);
    lv_obj_clear_flag(content_, LV_OBJ_FLAG_SCROLLABLE);

    status_ = lv_label_create(screen);
    lv_obj_set_pos(status_, 0, 480 - BOTTOM_H);
    lv_obj_set_size(status_, 320, BOTTOM_H);
    lv_label_set_long_mode(status_, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_bg_color(status_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(status_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(status_, lv_color_hex(0x003366), 0);
    lv_obj_set_style_border_width(status_, 2, 0);
    lv_obj_set_style_text_color(status_, lv_color_hex(0x003366), 0);
    lv_obj_set_style_text_font(status_, &lv_font_montserrat_14, 0);
    lv_obj_set_style_pad_left(status_, 6, 0);
    set_status("Listo");
}

void Browser::back_cb(lv_event_t *e) { ((Browser *)lv_event_get_user_data(e))->go_back(); }
void Browser::fwd_cb(lv_event_t *e) { ((Browser *)lv_event_get_user_data(e))->go_forward(); }
void Browser::reload_cb(lv_event_t *e) { ((Browser *)lv_event_get_user_data(e))->reload(); }

void Browser::opt_dropdown_cb(lv_event_t *e) {
    Browser *self = (Browser *)lv_event_get_user_data(e);
    lv_obj_t *dd = (lv_obj_t *)lv_event_get_target(e);
    uint16_t idx = lv_dropdown_get_selected(dd);
    if (idx == 1) {
        lv_obj_t * mbox = lv_msgbox_create(lv_screen_active());
        lv_msgbox_add_title(mbox, "Acerca de");
        lv_msgbox_add_text(mbox, "Navegador Retro ESP32\n\nRepositorio: https://github.com/kaber420/lvgl-browser\n\nAutor: Fco Ivan Romero Guzman\n\nLicencia: MIT");
        lv_msgbox_add_close_button(mbox);
        self->set_status("Mostrando Acerca de...");
    }
    lv_dropdown_set_selected(dd, 0);
}

void Browser::ta_event_cb(lv_event_t *e) {
    Browser *self = (Browser *)lv_event_get_user_data(e);
    lv_obj_t *ta = (lv_obj_t *)lv_event_get_target(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
        lv_keyboard_set_textarea(self->keyboard_, ta);
        lv_obj_remove_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(self->keyboard_);
    }
}

void Browser::kb_event_cb(lv_event_t *e) {
    Browser *self = (Browser *)lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *kb = (lv_obj_t *)lv_event_get_target(e);
    lv_obj_t *ta = lv_keyboard_get_textarea(kb);
    
    if (code == LV_EVENT_READY) {
        if (ta == self->url_textarea_) {
            std::string new_url = lv_textarea_get_text(ta);
            self->navigate(new_url);
        } else {
            if (self->inputs_.find(ta) != self->inputs_.end()) {
                InputData &data = self->inputs_[ta];
                std::string text = lv_textarea_get_text(ta);
                std::string query = data.action + "?" + data.param + "=" + url_encode(text);
                self->navigate(query);
            }
        }
        lv_obj_add_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_state(ta, LV_STATE_FOCUSED);
    } else if (code == LV_EVENT_CANCEL) {
        lv_obj_add_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_state(ta, LV_STATE_FOCUSED);
        if (ta == self->url_textarea_) {
            lv_textarea_set_text(ta, self->base_url_.c_str());
        }
    }
}

void Browser::navigate(const std::string &url) {
    std::string u = base_url_.empty() ? url : resolve_url(base_url_, url);
    if (u.empty()) return;
    if (hpos_ >= 0 && (int)history_.size() - 1 > hpos_) history_.resize(hpos_ + 1);
    history_.push_back(u);
    hpos_++;
    load_url(u);
}

void Browser::go_back() {
    if (hpos_ > 0) {
        hpos_--;
        load_url(history_[hpos_]);
    }
}

void Browser::go_forward() {
    if (hpos_ < (int)history_.size() - 1) {
        hpos_++;
        load_url(history_[hpos_]);
    }
}

void Browser::reload() {
    if (hpos_ >= 0) load_url(history_[hpos_]);
}

void Browser::load_url(const std::string &url) {
    if (url.rfind("file://", 0) == 0) {
        std::string path = url.substr(7);
        if (path.rfind("sdcard", 0) == 0) path = path.substr(6);
        if (path.empty() || path[0] != '/') path = "/" + path;
        set_addr(url);
        if (!load_file(path.c_str())) set_status("Archivo no encontrado");
        return;
    }
    set_addr(url);
    
    // -- Lógica de Caché en RAM --
    if (cache_.count(url)) {
        set_status("Cargado desde Caché (RAM)");
        base_url_ = url;
        render_tlv(cache_[url]);
        return;
    }
    
    set_status("Cargando " + host_of(url) + " ...");
    if (!fetcher_.start(url)) set_status("Error iniciando carga");
}

void Browser::tick() {
    if (fetcher_.in_progress()) {
        std::string body, final;
        int code = 0;
        bool ok = false;
        if (fetcher_.result(body, code, final, ok)) {
            fetcher_.reset();
            handle_response(body, code, final, ok);
        }
    }
    process_image_queue();
}

void Browser::process_image_queue() {
    if (img_fetcher_.in_progress()) {
        std::string body, final_url;
        int code = 0;
        bool ok = false;
        if (img_fetcher_.result(body, code, final_url, ok)) {
            img_fetcher_.reset();
            if (ok && code == 200 && !body.empty() && !img_queue_.empty()) {
                lv_obj_t *img_obj = img_queue_.front().img_obj;
                if (lv_obj_is_valid(img_obj)) {
                    ImageResource *res = new ImageResource();
                    res->data = (uint8_t *)malloc(body.size());
                    if (res->data) {
                        memcpy(res->data, body.data(), body.size());
                        memset(&res->dsc, 0, sizeof(lv_image_dsc_t));
                        res->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
                        res->dsc.header.cf = LV_COLOR_FORMAT_RAW;
                        res->dsc.data = res->data;
                        res->dsc.data_size = body.size();
                        
                        std::string url_lower = img_queue_.front().url;
                        for (auto &c : url_lower) if (c >= 'A' && c <= 'Z') c += 32;
                        bool is_gif = (url_lower.size() >= 4 && url_lower.substr(url_lower.size() - 4) == ".gif");
                        if (is_gif) {
                            lv_gif_set_src(img_obj, &res->dsc);
                        } else {
                            lv_image_set_src(img_obj, &res->dsc);
                        }
                        
                        images_.push_back(res);
                        Serial.printf("[image] Loaded %u bytes from %s\n", (unsigned)body.size(), img_queue_.front().url.c_str());
                    } else {
                        delete res;
                        Serial.println("[image] malloc failed");
                    }
                }
            }
            if (!img_queue_.empty()) {
                img_queue_.erase(img_queue_.begin());
            }
        }
    } else if (!img_queue_.empty()) {
        std::string u = resolve_url(base_url_, img_queue_.front().url);
        if (!img_fetcher_.start(u)) {
            img_queue_.erase(img_queue_.begin()); // Failed to start, skip
        }
    }
}

void Browser::handle_response(const std::string &body, int code, const std::string &final_url, bool ok) {
    if (!ok) {
        set_status("Error de red");
        return;
    }
    if (code != 200) {
        set_status("HTTP " + std::to_string(code));
        return;
    }
    base_url_ = final_url;
    
    // Evitar OOM: Límite de 5 páginas en caché
    if (cache_.count(final_url) == 0) {
        if (cache_lru_.size() >= 5) {
            std::string oldest = cache_lru_.front();
            cache_lru_.erase(cache_lru_.begin());
            cache_.erase(oldest);
        }
        cache_lru_.push_back(final_url);
    }
    
    // Guardar en caché PSRAM
    std::vector<uint8_t> payload(body.begin(), body.end());
    cache_[final_url] = payload;
    
    title_ = host_of(final_url);
    set_status(title_);
    
    // Todo lo que recibimos ahora es 100% TLV (El Gateway hace el trabajo pesado)
    Serial.printf("[web] %u bytes TLV recibidos y en cache\n", (unsigned)payload.size());
    render_tlv(payload);
}

void Browser::load_tlv(const uint8_t *payload, size_t len, const std::string &base) {
    base_url_ = base;
    title_ = "demo";
    set_addr(base);
    set_status(title_);
    
    std::vector<uint8_t> payload_vec(payload, payload + len);
    render_tlv(payload_vec);
}

bool Browser::load_file(const char *path) {
#if USE_SD
    File f;
    if (SD_USE_MMC) f = SD_MMC.open(path);
    else f = SD.open(path);
    if (!f) {
        set_status("No encontrado en SD: " + std::string(path));
        Serial.printf("[sd] no se pudo abrir %s\n", path);
        return false;
    }
    size_t sz = f.size();
    if (sz == 0 || sz > 300 * 1024) {
        f.close();
        set_status("Archivo invalido");
        return false;
    }
    char *buf = (char *)malloc(sz + 1);
    if (!buf) {
        f.close();
        return false;
    }
    f.read((uint8_t *)buf, sz);
    buf[sz] = 0;
    f.close();

    base_url_ = std::string("file://sdcard") + path;
    
    std::vector<uint8_t> payload((uint8_t*)buf, (uint8_t*)buf + sz);
    free(buf);

    title_ = std::string(path);
    set_addr(base_url_);
    set_status(title_);
    
    render_tlv(payload);
    return true;
#else
    (void)path;
    set_status("SD desactivada");
    return false;
#endif
}

void Browser::clear_images() {
    for (auto res : images_) {
        if (res->data) free(res->data);
        delete res;
    }
    images_.clear();
    img_queue_.clear();
    img_fetcher_.reset();
}

void Browser::render_tlv(const std::vector<uint8_t> &payload) {
    clear_images();
    lv_obj_clean(content_);
    link_map_.clear();
    inputs_.clear();
    
    lv_obj_set_style_bg_color(viewport_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(content_, lv_color_hex(0xFFFFFF), 0);
    
    TlvParser::parse_and_render(payload.data(), payload.size(), content_,
        [this](lv_obj_t* ta, const std::string& action, const std::string& param) {
            this->inputs_[ta] = {action, param};
            lv_obj_add_event_cb(ta, Browser::ta_event_cb, LV_EVENT_ALL, this);
        });
}

void Browser::on_click(lv_event_t *e) {
    Browser *self = (Browser *)lv_event_get_user_data(e);
    lv_obj_t *tgt = (lv_obj_t *)lv_event_get_target(e);
    auto it = self->link_map_.find(tgt);
    if (it == self->link_map_.end()) return;
    self->visited_.insert(it->second);
    self->navigate(it->second);
}
