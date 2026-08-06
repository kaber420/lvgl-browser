#include "html_parser.h"

#include <stdlib.h>
#include <string.h>

static inline bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static void trim(std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && is_space(s[a])) a++;
    while (b > a && is_space(s[b - 1])) b--;
    if (a > 0 || b < s.size()) s = s.substr(a, b - a);
}

static std::string lower(const std::string &s) {
    std::string r = s;
    for (auto &c : r)
        if (c >= 'A' && c <= 'Z') c += 32;
    return r;
}

// Extract the value of `key` from a tag's attribute list (s..e excludes '<' and '>').
static std::string attr(const char *s, const char *e, const char *key) {
    size_t klen = strlen(key);
    const char *p = s;
    while (p < e) {
        while (p < e && is_space(*p)) p++;
        if ((size_t)(e - p) >= klen && strncmp(p, key, klen) == 0) {
            const char *after = p + klen;
            while (after < e && is_space(*after)) after++;
            if (after < e && *after == '=') {
                after++;
                while (after < e && is_space(*after)) after++;
                if (after < e && (*after == '"' || *after == '\'')) {
                    char q = *after++;
                    const char *q2 = after;
                    while (q2 < e && *q2 != q) q2++;
                    return std::string(after, q2 - after);
                }
                const char *v = after;
                while (after < e && !is_space(*after) && *after != '>') after++;
                return std::string(v, after - v);
            }
        }
        while (p < e && !is_space(*p)) p++;
    }
    return "";
}

static uint32_t parse_hex_color(const std::string &s) {
    if (s.empty()) return 0xFFFFFF;
    const char *p = s.c_str();
    if (*p == '#') p++;
    char *end = nullptr;
    uint32_t v = strtoul(p, &end, 16);
    if (end == p) return 0xFFFFFF;
    return v & 0xFFFFFF;
}

HtmlBlock *HTMLParser::get_current_node() {
    if (stack_indices_.empty()) return nullptr;
    HtmlBlock *cur = &page_->blocks[stack_indices_[0]];
    for (size_t i = 1; i < stack_indices_.size(); ++i) {
        cur = &cur->children[stack_indices_[i]];
    }
    return cur;
}

void HTMLParser::open_container(HtmlBlock::Type type, const std::string &cls, const std::string &bgcolor,
                                const std::string &fgcolor, const std::string &align,
                                const std::string &width, const std::string &height, bool bold) {
    commit();
    HtmlBlock b(type);
    
    if (!cls.empty() && classes_.count(cls)) {
        auto &c = classes_[cls];
        if (!c.bg.empty()) { b.bg = parse_hex_color(c.bg); b.has_bg = true; }
        if (!c.fg.empty()) { b.fg = parse_hex_color(c.fg); b.has_fg = true; }
        if (!c.border_color.empty()) b.border_color = parse_hex_color(c.border_color);
        b.border_width = c.border_width;
        b.padding = c.padding;
        b.text_align = c.text_align;
    }
    
    if (!bgcolor.empty()) {
        b.bg = parse_hex_color(bgcolor);
        b.has_bg = true;
    }
    if (!fgcolor.empty()) {
        b.fg = parse_hex_color(fgcolor);
        b.has_fg = true;
    }
    if (!align.empty()) b.align = align;
    b.width = width;
    b.height = height;
    b.bold = bold;
    if (stack_indices_.empty()) {
        page_->blocks.push_back(b);
        stack_indices_.push_back(page_->blocks.size() - 1);
    } else {
        HtmlBlock *parent = get_current_node();
        parent->children.push_back(b);
        stack_indices_.push_back(parent->children.size() - 1);
    }
}

void HTMLParser::close_container() {
    commit();
    if (!stack_indices_.empty()) stack_indices_.pop_back();
}

void HTMLParser::reset() {
    page_ = nullptr;
    cur_.clear();
    href_.clear();
    title_.clear();
    heading_ = 0;
    marquee_ = false;
    bold_ = italic_ = under_ = center_ = 0;
    in_skip_ = false;
    skip_name_.clear();
    in_title_ = false;
    stack_indices_.clear();
    classes_.clear();
    style_text_.clear();
}

void HTMLParser::parse_css(const std::string &css) {
    size_t pos = 0;
    while (pos < css.size()) {
        size_t start = css.find('.', pos);
        if (start == std::string::npos) break;
        size_t brace_start = css.find('{', start);
        if (brace_start == std::string::npos) break;
        size_t brace_end = css.find('}', brace_start);
        if (brace_end == std::string::npos) break;

        std::string class_name = css.substr(start + 1, brace_start - start - 1);
        trim(class_name);
        size_t space = class_name.find(' ');
        if (space != std::string::npos) class_name = class_name.substr(0, space);

        std::string block = css.substr(brace_start + 1, brace_end - brace_start - 1);
        CssClass cls;
        
        size_t bg_pos = block.find("background-color:");
        if (bg_pos == std::string::npos) bg_pos = block.find("background:");
        if (bg_pos != std::string::npos) {
            size_t v_start = block.find(':', bg_pos) + 1;
            size_t v_end = block.find(';', v_start);
            if (v_end == std::string::npos) v_end = block.size();
            std::string bg = block.substr(v_start, v_end - v_start);
            trim(bg);
            cls.bg = bg;
        }

        size_t cpos = 0;
        while (cpos < block.size()) {
            size_t found = block.find("color:", cpos);
            if (found == std::string::npos) break;
            if (found > 0 && block[found - 1] == '-') {
                cpos = found + 6;
                continue;
            }
            size_t v_start = found + 6;
            size_t v_end = block.find(';', v_start);
            if (v_end == std::string::npos) v_end = block.size();
            std::string fg = block.substr(v_start, v_end - v_start);
            trim(fg);
            cls.fg = fg;
            break;
        }
        
        size_t pad_pos = block.find("padding:");
        if (pad_pos != std::string::npos) {
            size_t v_start = block.find(':', pad_pos) + 1;
            size_t v_end = block.find(';', v_start);
            if (v_end == std::string::npos) v_end = block.size();
            std::string pad = block.substr(v_start, v_end - v_start);
            trim(pad);
            cls.padding = atoi(pad.c_str());
        }

        size_t align_pos = block.find("text-align:");
        if (align_pos != std::string::npos) {
            size_t v_start = block.find(':', align_pos) + 1;
            size_t v_end = block.find(';', v_start);
            if (v_end == std::string::npos) v_end = block.size();
            std::string align = block.substr(v_start, v_end - v_start);
            trim(align);
            cls.text_align = align;
        }

        size_t border_pos = block.find("border:");
        if (border_pos != std::string::npos) {
            size_t v_start = block.find(':', border_pos) + 1;
            size_t v_end = block.find(';', v_start);
            if (v_end == std::string::npos) v_end = block.size();
            std::string bdr = block.substr(v_start, v_end - v_start);
            trim(bdr);
            cls.border_width = atoi(bdr.c_str());
            size_t hash = bdr.find('#');
            if (hash != std::string::npos) {
                cls.border_color = bdr.substr(hash);
                trim(cls.border_color);
            }
        }
        classes_[class_name] = cls;
        pos = brace_end + 1;
    }
}

void HTMLParser::parse(const char *html, size_t len, ParsedPage &out) {
    reset();
    page_ = &out;
    out.blocks.clear();
    out.title.clear();
    out.body_bg_url.clear();

    const char *p = html;
    const char *end = html + len;

    while (p < end) {
        if (*p == '<') {
            if (end - p >= 4 && strncmp(p, "<!--", 4) == 0) {
                const char *ce = strstr(p + 4, "-->");
                if (ce) p = ce + 3;
                else p = end;
                continue;
            }
            if (end - p >= 9 && strncmp(p, "<!DOCTYPE", 9) == 0) {
                const char *gt = strchr(p, '>');
                p = gt ? gt + 1 : end;
                continue;
            }
            const char *gt = strchr(p, '>');
            if (!gt) {
                add_char(*p);
                p++;
                continue;
            }
            handle_tag(p + 1, gt);
            p = gt + 1;
            continue;
        }
        if (*p == '&') {
            const char *semi = strchr(p, ';');
            if (semi && (size_t)(semi - p) <= 12) {
                size_t adv = handle_entity(p, semi);
                if (adv) {
                    p += adv;
                    continue;
                }
            }
        }
        add_char(*p);
        p++;
    }
    commit();
    // Auto-close any unclosed divs
    while (!stack_indices_.empty()) stack_indices_.pop_back();
    if (!title_.empty()) out.title = title_;
}

void HTMLParser::commit() {
    trim(cur_);
    if (cur_.empty()) return;
    HtmlBlock b;
    if (!href_.empty()) b.type = HtmlBlock::BLOCK_LINK;
    else if (heading_) b.type = HtmlBlock::BLOCK_HEADING;
    else if (marquee_) b.type = HtmlBlock::BLOCK_MARQUEE;
    else b.type = HtmlBlock::BLOCK_TEXT;
    b.text = cur_;
    b.href = href_;
    b.level = heading_;
    b.bold = bold_ > 0;
    b.italic = italic_ > 0;
    b.underline = under_ > 0;
    b.center = center_ > 0;
    
    HtmlBlock *parent = stack_indices_.empty() ? nullptr : get_current_node();
    if (parent) {
        b.has_fg = parent->has_fg;
        b.fg = parent->fg;
        b.has_bg = parent->has_bg;
        b.bg = parent->bg;
        b.text_align = parent->text_align;
        b.align = parent->align;
        if (parent->bold) b.bold = true;
    }
    
    if (stack_indices_.empty())
        page_->blocks.push_back(b);
    else
        parent->children.push_back(b);
    cur_.clear();
}

void HTMLParser::add_char(char c) {
    if (in_skip_) {
        if (skip_name_ == "style") style_text_ += c;
        return;
    }
    if (in_title_) {
        if (c != '\n' && c != '\r') title_ += c;
        return;
    }
    if (is_space(c)) {
        if (!cur_.empty() && cur_.back() != ' ') cur_ += ' ';
        return;
    }
    cur_ += c;
}

size_t HTMLParser::handle_entity(const char *p, const char *semi) {
    std::string ent(p + 1, semi);
    std::string dec;
    if (ent == "amp") dec = "&";
    else if (ent == "lt") dec = "<";
    else if (ent == "gt") dec = ">";
    else if (ent == "quot") dec = "\"";
    else if (ent == "apos") dec = "'";
    else if (ent == "nbsp") dec = " ";
    else if (ent == "copy") dec = "(c)";
    else if (ent == "reg") dec = "(R)";
    else if (ent == "trade") dec = "(TM)";
    else if (ent == "hellip") dec = "...";
    else if (ent == "mdash" || ent == "ndash") dec = "-";
    else if (ent == "bull" || ent == "middot") dec = "*";
    else if (ent == "plusmn") dec = "+-";
    else if (ent == "deg") dec = "o";
    else if (ent == "eacute") dec = "e";
    else if (ent == "egrave") dec = "e";
    else if (ent == "aacute") dec = "a";
    else if (ent == "agrave") dec = "a";
    else if (ent == "iacute") dec = "i";
    else if (ent == "oacute") dec = "o";
    else if (ent == "uacute") dec = "u";
    else if (ent == "ntilde") dec = "n";
    else if (ent == "ccedil") dec = "c";
    else if (ent == "uuml") dec = "u";
    else if (!ent.empty() && ent[0] == '#') {
        uint32_t v = 0;
        if (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X'))
            v = strtoul(ent.c_str() + 2, NULL, 16);
        else
            v = strtoul(ent.c_str() + 1, NULL, 10);
        if (v > 0 && v < 128) dec = (char)v;
        else if (v == 160) dec = " ";
    }
    if (dec.empty()) return 0;
    for (char c : dec) add_char(c);
    return (size_t)(semi - p) + 1;
}

void HTMLParser::handle_tag(const char *s, const char *e) {
    if (e <= s) return;
    if (*s == '/') {
        handle_close(lower(std::string(s + 1, e)));
        return;
    }
    const char *t = s;
    while (t < e && !is_space(*t) && *t != '>') t++;
    std::string name = lower(std::string(s, t));
    if (name.empty()) return;

    std::string href, src, alt, bgcolor, fgcolor, align, width, height, background;
    std::string cls = attr(s, e, "class");
    if (name == "a") href = attr(s, e, "href");
    if (name == "img") {
        src = attr(s, e, "src");
        alt = attr(s, e, "alt");
        if (alt.empty()) alt = "Imagen";
    }
    if (name == "body") background = attr(s, e, "background");

    bgcolor = attr(s, e, "bgcolor");
    {
        std::string style = attr(s, e, "style");
        if (!style.empty()) {
            // Extraer background-color / background
            if (bgcolor.empty()) {
                size_t pos = style.find("background-color:");
                if (pos != std::string::npos) {
                    size_t start = pos + 17;
                    size_t end = style.find(';', start);
                    if (end == std::string::npos) end = style.size();
                    bgcolor = style.substr(start, end - start);
                    trim(bgcolor);
                } else {
                    pos = style.find("background:");
                    if (pos != std::string::npos) {
                        size_t start = pos + 11;
                        size_t end = style.find(';', start);
                        if (end == std::string::npos) end = style.size();
                        bgcolor = style.substr(start, end - start);
                        trim(bgcolor);
                    }
                }
            }
            // Extraer color de texto — buscar "color:" pero NO "background-color:"
            size_t cpos = 0;
            while (cpos < style.size()) {
                size_t found = style.find("color:", cpos);
                if (found == std::string::npos) break;
                // Si hay un '-' justo antes, es background-color: — ignorar
                if (found > 0 && style[found - 1] == '-') {
                    cpos = found + 6;
                    continue;
                }
                size_t vstart = found + 6;
                size_t vend = style.find(';', vstart);
                if (vend == std::string::npos) vend = style.size();
                fgcolor = style.substr(vstart, vend - vstart);
                trim(fgcolor);
                break;
            }
        }
    }

    
    align = attr(s, e, "align");
    if (name == "img" || name == "table" || name == "td" || name == "th") {
        width = attr(s, e, "width");
        height = attr(s, e, "height");
    }
    handle_open(name, cls, href, src, alt, bgcolor, fgcolor, align, width, height, background);
}

void HTMLParser::handle_open(const std::string &n, const std::string &cls, const std::string &href,
                             const std::string &src, const std::string &alt,
                             const std::string &bgcolor, const std::string &fgcolor, 
                             const std::string &align,
                             const std::string &width, const std::string &height,
                             const std::string &background) {
    if (in_skip_) return;
    if (n == "script" || n == "style" || n == "noscript" || n == "template" ||
        n == "svg" || n == "iframe" || n == "textarea" || n == "select") {
        in_skip_ = true;
        skip_name_ = n;
        if (n == "style") style_text_.clear();
        return;
    }
    if (n == "body") {
        if (!background.empty()) page_->body_bg_url = background;
        if (!bgcolor.empty()) {
            page_->body_bgcolor = parse_hex_color(bgcolor);
            page_->body_has_bgcolor = true;
        }
        return;
    }
    if (n == "title") {
        in_title_ = true;
        title_.clear();
        return;
    }
    if (n == "br") {
        commit();
        HtmlBlock b(HtmlBlock::BLOCK_BR);
        if (stack_indices_.empty()) page_->blocks.push_back(b);
        else get_current_node()->children.push_back(b);
        return;
    }
    if (n == "hr") {
        commit();
        HtmlBlock b(HtmlBlock::BLOCK_HR);
        if (stack_indices_.empty()) page_->blocks.push_back(b);
        else get_current_node()->children.push_back(b);
        return;
    }
    if (n == "img") {
        commit();
        HtmlBlock b(HtmlBlock::BLOCK_IMG);
        b.text = alt;
        b.src = src;
        if (stack_indices_.empty()) page_->blocks.push_back(b);
        else get_current_node()->children.push_back(b);
        return;
    }
    if (n == "div" || n == "header" || n == "footer" || n == "nav" ||
        n == "p" || (n.size() == 2 && n[0] == 'h' && n[1] >= '1' && n[1] <= '6')) {
        open_container(HtmlBlock::BLOCK_DIV, cls, bgcolor, fgcolor, align, width, height, 
                       (n.size() == 2 && n[0] == 'h'));
        return;
    }
    if (n == "table") {
        open_container(HtmlBlock::BLOCK_TABLE, cls, bgcolor, fgcolor, align, width, height);
        return;
    }
    if (n == "tr") {
        open_container(HtmlBlock::BLOCK_TR, cls, bgcolor, fgcolor, align, width, height);
        return;
    }
    if (n == "td") {
        open_container(HtmlBlock::BLOCK_TD, cls, bgcolor, fgcolor, align, width, height);
        return;
    }
    if (n == "th") {
        open_container(HtmlBlock::BLOCK_TD, cls, bgcolor, fgcolor, align, width, height, true);
        return;
    }
    if (n == "li" || n == "ul" || n == "ol" ||
        n == "blockquote" || n == "section" || n == "article" || n == "aside" ||
        n == "main" || n == "fieldset" || n == "dl" || n == "dd" || n == "dt") {
        commit();
        return;
    }
    if (n == "a") {
        commit();
        href_ = href;
        return;
    }
    if (n == "b" || n == "strong") { commit(); bold_++; return; }
    if (n == "i" || n == "em" || n == "cite") { commit(); italic_++; return; }
    if (n == "u" || n == "ins") { commit(); under_++; return; }
    if (n == "center") { commit(); center_++; return; }
    if (n == "marquee") { commit(); marquee_ = true; return; }
    if (n == "font" || n == "pre") { commit(); return; }
    // all other tags are ignored
}

void HTMLParser::handle_close(const std::string &n) {
    if (in_skip_) {
        if (n == skip_name_) {
            in_skip_ = false;
            if (n == "style") parse_css(style_text_);
        }
        return;
    }
    if (n == "title") { in_title_ = false; return; }
    if (n == "a") { commit(); href_.clear(); return; }
    if (n == "b" || n == "strong") { commit(); if (bold_) bold_--; return; }
    if (n == "i" || n == "em" || n == "cite") { commit(); if (italic_) italic_--; return; }
    if (n == "u" || n == "ins") { commit(); if (under_) under_--; return; }
    if (n == "center") { commit(); if (center_) center_--; return; }
    if (n == "marquee") { commit(); marquee_ = false; return; }
    if (n == "div" || n == "header" || n == "footer" || n == "nav" ||
        n == "table" || n == "tr" || n == "td" || n == "th" ||
        n == "p" || (n.size() == 2 && n[0] == 'h' && n[1] >= '1' && n[1] <= '6')) {
        commit();
        if (!stack_indices_.empty()) stack_indices_.pop_back();
        return;
    }
}

