#pragma once

#include <Arduino.h>
#include <lvgl.h>

#include <atomic>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "tlv_parser.h"

struct Url {
    std::string scheme;
    std::string host;
    std::string port;
    std::string path;
};

struct InputData {
    std::string action;
    std::string param;
};

bool parse_url(const std::string &u, Url &out);
std::string resolve_url(const std::string &base, const std::string &ref);
std::string host_of(const std::string &url);

// Blocking HTTP GET that follows redirects. Returns the final URL used.
bool http_get(const std::string &url, std::string &body, int &code, std::string &final_url);

// Runs http_get() on a background task so the UI keeps responding.
class HttpFetcher {
public:
    bool start(const std::string &url);
    bool in_progress() const { return working_.load(); }
    bool result(std::string &body, int &code, std::string &final_url, bool &ok);
    void reset();

private:
    static void task(void *arg);
    void run();

    std::atomic<bool> working_{false};
    std::atomic<bool> done_{false};
    std::string url_, body_, final_url_;
    int code_ = 0;
    bool ok_ = false;
};

// Retro 90s browser chrome + page renderer built on LVGL.
class Browser {
public:
    void begin(lv_obj_t *screen);
    void tick();
    void navigate(const std::string &url);
    void go_back();
    void go_forward();
    void reload();
    void load_tlv(const uint8_t *payload, size_t len, const std::string &base);
    bool load_file(const char *path);  // lee un .html de la microSD y lo renderiza

    struct ImageResource {
        lv_image_dsc_t dsc;
        uint8_t *data;
    };

private:
    static void back_cb(lv_event_t *e);
    static void fwd_cb(lv_event_t *e);
    static void reload_cb(lv_event_t *e);
    static void on_click(lv_event_t *e);
    static void opt_dropdown_cb(lv_event_t *e);
    static void ta_event_cb(lv_event_t *e);
    static void kb_event_cb(lv_event_t *e);

    void load_url(const std::string &url);
    void handle_response(const std::string &body, int code, const std::string &final_url, bool ok);
    void render_tlv(const std::vector<uint8_t> &payload);
    void set_status(const std::string &s);
    void set_addr(const std::string &s);
    
    void clear_images();
    void process_image_queue();

    std::string base_url_;
    std::string title_;
    std::vector<std::string> history_;
    int hpos_ = -1;
    HttpFetcher fetcher_;
    std::set<std::string> visited_;
    std::map<lv_obj_t *, std::string> link_map_;
    std::map<lv_obj_t *, InputData> inputs_;
    std::map<std::string, std::vector<uint8_t>> cache_; // Caché en PSRAM
    std::vector<std::string> cache_lru_; // Límite para evitar OOM

    struct ImageRequest {
        lv_obj_t *img_obj;
        std::string url;
    };
    std::vector<ImageRequest> img_queue_;
    HttpFetcher img_fetcher_;
    std::vector<ImageResource*> images_;

    lv_obj_t *viewport_ = nullptr;
    lv_obj_t *content_ = nullptr;
    lv_obj_t *url_textarea_ = nullptr;
    lv_obj_t *keyboard_ = nullptr;
    lv_obj_t *opt_dropdown_ = nullptr;
    lv_obj_t *status_ = nullptr;
};
