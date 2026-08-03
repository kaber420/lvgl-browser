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



bool http_get(const std::string &url, std::string &body, int &code, std::string &final_url) {
    Serial.printf("[http_get] Starting HTTPClient request for: %s\n", url.c_str());
    final_url = url;
    body.clear();

    std::string current_url = url;
    for (int attempt = 0; attempt < 5; attempt++) {
        Url u;
        if (!parse_url(current_url, u)) {
            Serial.printf("[http_get] Failed to parse URL: %s\n", current_url.c_str());
            return false;
        }

        WiFiClientSecure clientSecure;
        WiFiClient clientPlain;

        HTTPClient http;
        http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);

        const char *headerKeys[] = {"Location"};
        http.collectHeaders(headerKeys, 1);

        int httpCode = 0;

        if (u.scheme == "https") {
            clientSecure.setInsecure();
            if (!http.begin(clientSecure, current_url.c_str())) {
                Serial.println("[http_get] http.begin secure failed");
                return false;
            }
        } else {
            if (!http.begin(clientPlain, current_url.c_str())) {
                Serial.println("[http_get] http.begin failed");
                return false;
            }
        }
        http.setUserAgent(g_ua);
        http.setTimeout(8000);
        httpCode = http.GET();

        code = httpCode;
        Serial.printf("[http_get] Attempt %d: GET returned code %d\n", attempt + 1, httpCode);

        if (httpCode < 0) {
            Serial.printf("[http_get] Connection failed: %s\n", http.errorToString(httpCode).c_str());
            http.end();
            return false;
        }

        // Handle redirect
        if (httpCode == 301 || httpCode == 302 || httpCode == 303 || httpCode == 307 || httpCode == 308) {
            std::string loc;
            if (http.hasHeader("Location")) {
                loc = http.header("Location").c_str();
            }
            if (loc.empty()) {
                Serial.println("[http_get] Redirect status but no Location header found");
                http.end();
                return false;
            }
            std::string nu = resolve_url(final_url, loc);
            Serial.printf("[http_get] Redirecting to: %s\n", nu.c_str());
            final_url = nu;
            current_url = nu;
            http.end();
            continue;
        }

        // Success / normal response - Read body
        String s = http.getString();
        body.assign(s.c_str(), s.length());

        Serial.printf("[http_get] Request finished. Code: %d, Body size: %u bytes\n", code, (unsigned)body.size());
        http.end();
        return true;
    }

    Serial.println("[http_get] Redirect loop limit exceeded");
    return false;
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
    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_set_size(bar, 320, TOP_H);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0xC0C0C0), 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);

    auto make_btn = [&](int x, const char *t, lv_event_cb_t cb) {
        lv_obj_t *b = lv_button_create(bar);
        lv_obj_set_pos(b, x, 2);
        lv_obj_set_size(b, 36, 36);
        lv_obj_set_style_pad_all(b, 0, 0);
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, this);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, t);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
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
    lv_obj_add_event_cb(opt_dropdown_, opt_dropdown_cb, LV_EVENT_VALUE_CHANGED, this);

    url_textarea_ = lv_textarea_create(bar);
    lv_obj_set_pos(url_textarea_, 212, 4);
    lv_obj_set_size(url_textarea_, 100, 32);
    lv_textarea_set_one_line(url_textarea_, true);
    lv_obj_set_style_text_font(url_textarea_, &lv_font_montserrat_14, 0);
    lv_obj_add_event_cb(url_textarea_, ta_event_cb, LV_EVENT_ALL, this);
    set_addr("");
    
    keyboard_ = lv_keyboard_create(screen);
    lv_keyboard_set_textarea(keyboard_, url_textarea_);
    lv_obj_add_flag(keyboard_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(keyboard_, kb_event_cb, LV_EVENT_READY, this);
    lv_obj_add_event_cb(keyboard_, kb_event_cb, LV_EVENT_CANCEL, this);

    viewport_ = lv_obj_create(screen);
    lv_obj_set_pos(viewport_, 0, TOP_H);
    lv_obj_set_size(viewport_, 320, 480 - TOP_H - BOTTOM_H);
    lv_obj_set_style_bg_color(viewport_, lv_color_hex(0xC0C0C0), 0);
    lv_obj_set_style_border_width(viewport_, 0, 0);
    lv_obj_set_style_pad_all(viewport_, 0, 0);
    lv_obj_set_scroll_dir(viewport_, LV_DIR_ALL);

    content_ = lv_obj_create(viewport_);
    lv_obj_set_pos(content_, 0, 0);
    lv_obj_set_size(content_, DESKTOP_W, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(content_, lv_color_hex(0xC0C0C0), 0);
    lv_obj_set_style_border_width(content_, 0, 0);
    lv_obj_set_style_pad_all(content_, CONTENT_PAD, 0);
    lv_obj_set_flex_flow(content_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(content_, LV_OBJ_FLAG_SCROLLABLE);

    status_ = lv_label_create(screen);
    lv_obj_set_pos(status_, 0, 480 - BOTTOM_H);
    lv_obj_set_size(status_, 320, BOTTOM_H);
    lv_label_set_long_mode(status_, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_bg_color(status_, lv_color_hex(0xC0C0C0), 0);
    lv_obj_set_style_border_color(status_, lv_color_hex(0x808080), 0);
    lv_obj_set_style_border_width(status_, 1, 0);
    lv_obj_set_style_text_color(status_, lv_color_hex(0x000000), 0);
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
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
        lv_obj_remove_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(self->keyboard_);
    }
}

void Browser::kb_event_cb(lv_event_t *e) {
    Browser *self = (Browser *)lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        std::string new_url = lv_textarea_get_text(self->url_textarea_);
        self->navigate(new_url);
        lv_obj_add_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_state(self->url_textarea_, LV_STATE_FOCUSED);
    } else if (code == LV_EVENT_CANCEL) {
        lv_obj_add_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_state(self->url_textarea_, LV_STATE_FOCUSED);
        lv_textarea_set_text(self->url_textarea_, self->base_url_.c_str());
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
    set_status("Cargando " + host_of(url) + " ...");
    set_addr(url);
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
    ParsedPage page;
    HTMLParser parser;
    parser.parse(body.c_str(), body.size(), page);
    title_ = page.title.empty() ? host_of(final_url) : page.title;
    set_status(title_);
    Serial.printf("[web] %u bytes -> %u bloques, titulo: %s\n", (unsigned)body.size(),
                  (unsigned)page.blocks.size(), title_.c_str());
    render(page);
}

void Browser::load_html(const char *html, size_t len, const std::string &base) {
    base_url_ = base;
    ParsedPage page;
    HTMLParser parser;
    parser.parse(html, len, page);
    title_ = page.title.empty() ? "demo" : page.title;
    set_addr(base);
    set_status(title_);
    Serial.printf("[demo] %u bytes -> %u bloques\n", (unsigned)len, (unsigned)page.blocks.size());
    render(page);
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
    ParsedPage page;
    HTMLParser parser;
    parser.parse(buf, sz, page);
    free(buf);

    title_ = page.title.empty() ? std::string(path) : page.title;
    set_addr(base_url_);
    set_status(title_);
    Serial.printf("[sd] %s: %u bytes -> %u bloques\n", path, (unsigned)sz,
                  (unsigned)page.blocks.size());
    render(page);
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

void Browser::render(const ParsedPage &page) {
    clear_images();
    lv_obj_clean(content_);
    link_map_.clear();
    for (const auto &b : page.blocks) render_block(b);
}

void Browser::render_block(const HtmlBlock &b) {
    if (b.type == HtmlBlock::BLOCK_BR) {
        lv_obj_t *s = lv_obj_create(content_);
        lv_obj_set_width(s, lv_pct(100));
        lv_obj_set_height(s, 8);
        lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(s, 0, 0);
        return;
    }
    if (b.type == HtmlBlock::BLOCK_HR) {
        lv_obj_t *h = lv_obj_create(content_);
        lv_obj_set_width(h, lv_pct(100));
        lv_obj_set_height(h, 1);
        lv_obj_clear_flag(h, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_bg_color(h, lv_color_hex(0x808080), 0);
        lv_obj_set_style_border_width(h, 0, 0);
        return;
    }
    if (b.type == HtmlBlock::BLOCK_IMG) {
        std::string url_lower = b.src;
        for (auto &c : url_lower) if (c >= 'A' && c <= 'Z') c += 32;
        bool is_gif = (url_lower.size() >= 4 && url_lower.substr(url_lower.size() - 4) == ".gif");
        
        lv_obj_t *img = is_gif ? lv_gif_create(content_) : lv_image_create(content_);
        lv_obj_set_style_pad_all(img, 4, 0);
        if (!b.src.empty()) {
            img_queue_.push_back({img, b.src});
        }
        return;
    }
    if (b.type == HtmlBlock::BLOCK_MARQUEE) {
        render_marquee(b);
        return;
    }
    if (b.type == HtmlBlock::BLOCK_DIV || 
        b.type == HtmlBlock::BLOCK_TABLE || 
        b.type == HtmlBlock::BLOCK_TR || 
        b.type == HtmlBlock::BLOCK_TD) {
        render_container(b, content_);
        return;
    }

    lv_obj_t *l = lv_label_create(content_);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_label_set_text(l, b.text.c_str());

    const lv_font_t *font = &lv_font_montserrat_14;
    if (b.type == HtmlBlock::BLOCK_HEADING) {
        font = (b.level <= 2) ? &lv_font_montserrat_24 : &lv_font_montserrat_16;
        lv_obj_set_style_margin_top(l, 10, 0);
        if (b.level >= 4) lv_obj_set_style_margin_top(l, 6, 0);
    } else {
        lv_obj_set_style_margin_top(l, 2, 0);
    }
    lv_obj_set_style_text_font(l, font, 0);

    if (b.type == HtmlBlock::BLOCK_LINK) {
        bool vis = !b.href.empty() && visited_.count(b.href) > 0;
        lv_obj_set_style_text_color(l, lv_color_hex(vis ? 0x551A8B : 0x0000EE), 0);
        lv_obj_set_style_text_decor(l, LV_TEXT_DECOR_UNDERLINE, 0);
        if (!b.href.empty()) {
            lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);
            link_map_[l] = b.href;
            lv_obj_add_event_cb(l, on_click, LV_EVENT_CLICKED, this);
        }
    } else {
        lv_obj_set_style_text_color(l, lv_color_hex(0x000000), 0);
    }

    if (b.center) lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
}

void Browser::render_marquee(const HtmlBlock &b) {
    lv_obj_t *c = lv_obj_create(content_);
    lv_obj_set_width(c, lv_pct(100));
    lv_obj_set_height(c, 24);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(c, lv_color_hex(0x000080), 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_radius(c, 0, 0);
    lv_obj_set_style_pad_all(c, 0, 0);

    lv_obj_t *m = lv_label_create(c);
    lv_label_set_text(m, b.text.c_str());
    lv_obj_set_style_text_color(m, lv_color_hex(0xFFFF00), 0);
    lv_obj_set_style_text_font(m, &lv_font_montserrat_14, 0);
    lv_obj_align(m, LV_ALIGN_LEFT_MID, 0, 0);

    lv_point_t sz;
    lv_text_get_size(&sz, b.text.c_str(), &lv_font_montserrat_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, m);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_x);
    lv_anim_set_values(&a, CONTENT_W, -sz.x);
    lv_anim_set_duration(&a, 3000 + sz.x * 12);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

void Browser::render_container(const HtmlBlock &b, lv_obj_t *parent) {
    if (b.type == HtmlBlock::BLOCK_TEXT || b.type == HtmlBlock::BLOCK_HEADING) {
        if (!b.text.empty()) {
            lv_obj_t *l = lv_label_create(parent);
            lv_obj_set_width(l, lv_pct(100));
            lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
            
            if (b.text_align == "center" || b.align == "center" || b.center) {
                lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
            } else if (b.text_align == "right" || b.align == "right") {
                lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_RIGHT, 0);
            }
            
            lv_label_set_text(l, b.text.c_str());
            lv_obj_set_style_text_font(l, b.bold ? &lv_font_montserrat_16 : &lv_font_montserrat_14, 0);
            
            uint32_t txt_color = 0xFFFFFF;
            if (b.has_fg) txt_color = b.fg;
            else if (b.has_bg) txt_color = is_dark(b.bg) ? 0xFFFFFF : 0x000000;
            lv_obj_set_style_text_color(l, lv_color_hex(txt_color), 0);
        }
        return;
    }

    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_set_style_border_width(box, b.border_width, 0);
    if (b.border_width > 0) {
        lv_obj_set_style_border_color(box, lv_color_hex(b.border_color), 0);
    }
    lv_obj_set_style_radius(box, 0, 0);
    lv_obj_set_style_pad_all(box, b.padding, 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    if (b.type == HtmlBlock::BLOCK_TR) {
        lv_obj_set_width(box, lv_pct(100));
        lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    } else if (b.type == HtmlBlock::BLOCK_TD) {
        if (!b.width.empty() && b.width.find("%") == std::string::npos) {
            lv_obj_set_width(box, atoi(b.width.c_str()));
        } else if (!b.width.empty() && b.width.find("%") != std::string::npos) {
            lv_obj_set_width(box, lv_pct(atoi(b.width.c_str())));
        } else {
            lv_obj_set_flex_grow(box, 1);
        }
        lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    } else { // BLOCK_DIV or BLOCK_TABLE
        lv_obj_set_width(box, lv_pct(100));
        lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    }

    if (b.has_bg) {
        lv_obj_set_style_bg_color(box, lv_color_hex(b.bg), 0);
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    }

    bool has_children = !b.children.empty();

    // Auto-detect columns legacy logic only for DIV
    bool is_cols = b.type == HtmlBlock::BLOCK_DIV && has_children && b.children.size() == 2
                   && b.children[0].type == HtmlBlock::BLOCK_DIV
                   && b.children[1].type == HtmlBlock::BLOCK_DIV;

    if (is_cols) {
        lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
        for (const auto &child : b.children) {
            lv_obj_t *col = lv_obj_create(box);
            lv_obj_set_width(col, lv_pct(50));
            lv_obj_set_style_border_width(col, 0, 0);
            lv_obj_set_style_radius(col, 0, 0);
            lv_obj_set_style_pad_all(col, 4, 0);
            lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
            lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
            render_container(child, col);
        }
    } else {
        for (const auto &child : b.children) {
            render_container(child, box);
        }
    }
}

void Browser::on_click(lv_event_t *e) {
    Browser *self = (Browser *)lv_event_get_user_data(e);
    lv_obj_t *tgt = (lv_obj_t *)lv_event_get_target(e);
    auto it = self->link_map_.find(tgt);
    if (it == self->link_map_.end()) return;
    self->visited_.insert(it->second);
    self->navigate(it->second);
}
