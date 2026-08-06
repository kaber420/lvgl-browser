#pragma once

#include <Arduino.h>
#include <map>
#include <string>
#include <vector>

// One visual unit of the simplified page, equivalent to a "90s web" element.
struct HtmlBlock {
    enum Type : uint8_t {
        BLOCK_TEXT,
        BLOCK_HEADING,
        BLOCK_LINK,
        BLOCK_IMG,
        BLOCK_HR,
        BLOCK_MARQUEE,
        BLOCK_BR,
        BLOCK_DIV,
        BLOCK_TABLE,
        BLOCK_TR,
        BLOCK_TD,
        BLOCK_CENTER
    } type = BLOCK_TEXT;

    std::string text;   // display text (entities decoded)
    std::string href;   // target URL for LINK blocks
    std::string src;    // source URL for IMG blocks
    std::string align;  // align attribute (center/left/right)
    std::string width;  // width attribute (px or %)
    std::string height; // height attribute (px or %)
    uint8_t level = 0;  // heading level 1..6
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool center = false;

    uint32_t bg = 0xFFFFFF;
    bool has_bg = false;
    uint32_t fg = 0x000000;
    bool has_fg = false;
    uint32_t border_color = 0x000000;
    uint8_t border_width = 0;
    uint8_t padding = 4;
    std::string text_align = "";
    std::vector<HtmlBlock> children;

    HtmlBlock() = default;
    HtmlBlock(Type t) : type(t) {}
};

struct ParsedPage {
    std::vector<HtmlBlock> blocks;
    std::string title;        // from <title>
    std::string body_bg_url;  // from <body background="...">
    uint32_t body_bgcolor = 0xFFFFFF;  // from <body bgcolor="#xxx">
    bool body_has_bgcolor = false;

    bool empty() const { return blocks.empty(); }
};

// Streaming, lenient HTML tokenizer. Drops scripts/styles and most modern
// tags, collapses whitespace and decodes the common entities. Result is a
// flat list of blocks that renderers can draw as a retro text page.
class HTMLParser {
public:
    void parse(const char *html, size_t len, ParsedPage &out);

private:
    ParsedPage *page_ = nullptr;
    std::string cur_;       // text of the current run
    std::string href_;      // non-empty while inside <a href=...>
    std::string title_;     // <title> content
    int heading_ = 0;       // 1..6 while inside <hN>
    bool marquee_ = false;  // inside <marquee>
    int bold_ = 0, italic_ = 0, under_ = 0, center_ = 0;  // nesting counters
    bool in_skip_ = false;  // inside <script>/<style>/... -> ignore content
    std::string skip_name_;
    bool in_title_ = false;
    std::vector<size_t> stack_indices_;  // nesting stack indices for div containers
    HtmlBlock *get_current_node();

    void reset();
    void commit();
    void add_char(char c);
    size_t handle_entity(const char *p, const char *semi);
    void handle_tag(const char *s, const char *e);
    void handle_open(const std::string &name, const std::string &cls, const std::string &href,
                     const std::string &src, const std::string &alt,
                     const std::string &bgcolor, const std::string &fgcolor,
                     const std::string &align,
                     const std::string &width, const std::string &height,
                     const std::string &background);
    void handle_close(const std::string &name);

    void open_container(HtmlBlock::Type type, const std::string &cls, const std::string &bgcolor,
                        const std::string &fgcolor, const std::string &align,
                        const std::string &width, const std::string &height, bool bold = false);
    void close_container();
    void parse_css(const std::string &css);

    std::string style_text_;
    struct CssClass {
        std::string bg;
        std::string fg;
        std::string border_color;
        uint8_t border_width = 0;
        uint8_t padding = 4;
        std::string text_align;
    };
    std::map<std::string, CssClass> classes_;
};
