import argparse
import struct
import sys
from html.parser import HTMLParser
from pathlib import Path

MAX_W = 480
MAX_H = 640

# Absolute TLV Types (compatible with gateway/server/encoder.py)
TYPE_ABS_PAGE  = 0x10
TYPE_ABS_TEXT  = 0x11
TYPE_ABS_LINK  = 0x12
TYPE_ABS_INPUT = 0x13
TYPE_ABS_IMAGE = 0x14

# Altura visual de cada componente LVGL (incluye padding interno)
HEIGHT_MAP = {
    'h1': 32, 'h2': 26, 'h3': 22,
    'p': 18, 'span': 18,
    'a': 28, 'button': 28,
    'input': 32,
}

STYLE_MAP = {
    'h1': 1, 'h2': 1, 'h3': 1,
    'p': 0, 'span': 0,
}

# Ancho estimado por carácter (px) según el componente
CHAR_W = {
    'h1': 16, 'h2': 12, 'h3': 10,
    'p': 8, 'span': 8,
    'a': 9, 'button': 9,
    'input': 8,
}

# Padding horizontal interno del componente
PAD_X = {
    'h1': 6, 'h2': 6, 'h3': 6,
    'p': 6, 'span': 6,
    'a': 20, 'button': 20,   # botones: padding generoso
    'input': 10,
}

# Margen exterior entre elemento y borde de pantalla
MARGIN_X = {
    'h1': 4, 'h2': 4, 'h3': 4,
    'p': 4, 'span': 4,
    'a': 0, 'button': 0,
    'input': 4,
}

# Margen vertical entre elementos
MARGIN_Y_AFTER = {
    'h1': 4, 'h2': 4, 'h3': 4,
    'p': 2, 'span': 2,
    'a': 6, 'button': 6,
    'input': 6,
}

# Tags que no generan elemento visual (solo contenedor)
SKIP_TAGS = {'html', 'head', 'body', 'div', 'section', 'article',
             'main', 'nav', 'header', 'footer', 'script', 'style',
             'meta', 'link', 'title', 'noscript', 'form', 'ul', 'ol', 'li'}


def _estimate_layout(tag: str, texto: str, screen_w: int):
    """
    Calcula x, w para un elemento dado el tag y el texto.

    - Labels (h1-h3, p, span): ancho total disponible con margen lateral.
    - Botones (a, button):      ancho auto basado en texto, centrado en pantalla.
    - Inputs:                   ancho total con margen lateral.
    """
    mx = MARGIN_X[tag]
    px = PAD_X[tag]

    if tag in ('a', 'button'):
        # Ancho auto: estimación basada en caracteres
        text_w = len(texto) * CHAR_W[tag]
        w = min(text_w + px * 2, screen_w - mx * 2)
        w = max(w, 40)                          # mínimo razonable
        x = (screen_w - w) // 2                 # centrado
    else:
        # Ocupa el ancho disponible menos margen
        w = screen_w - mx * 2
        x = mx

    return x, w


class _LayoutParser(HTMLParser):
    """Parsea HTML con stdlib y acumula elementos con coordenadas absolutas."""

    def __init__(self, screen_w: int, screen_h: int):
        super().__init__()
        self.screen_w = screen_w
        self.screen_h = screen_h
        self.elements: list[dict] = []
        self._y = 4                              # margen superior inicial
        self._link_id = 1
        self._current_tag: str | None = None
        self._current_attrs: dict = {}
        self._text_buf: list[str] = []
        self._capture_text = False

    def handle_starttag(self, tag: str, attrs):
        tag = tag.lower()
        if tag in SKIP_TAGS:
            return
        if tag in HEIGHT_MAP:
            self._current_tag = tag
            self._current_attrs = dict(attrs)
            self._text_buf = []
            self._capture_text = True

    def handle_endtag(self, tag: str):
        tag = tag.lower()
        if tag != self._current_tag:
            return
        self._capture_text = False
        texto = " ".join(self._text_buf).strip()

        if tag == 'input':
            texto = (self._current_attrs.get('placeholder')
                     or self._current_attrs.get('name', ''))

        if not texto and tag != 'input':
            self._current_tag = None
            return

        h = HEIGHT_MAP[tag]
        x, w = _estimate_layout(tag, texto, self.screen_w)
        y = self._y

        # Linter: overflow
        overflows_x = (x + w > self.screen_w)
        overflows_y = (y + h > self.screen_h)
        if overflows_x or overflows_y:
            axis = 'X' if overflows_x else 'Y'
            sys.stderr.write(
                f"⚠️  [{tag}] '{texto[:20]}' desborda en {axis} "
                f"(pos={x},{y} size={w}×{h} pantalla={self.screen_w}×{self.screen_h})\n"
            )

        self.elements.append({
            'tag':        tag,
            'texto':      texto,
            'x':          x,
            'y':          y,
            'w':          w,
            'h':          h,
            'style':      STYLE_MAP.get(tag, 0),
            'link_id':    self._link_id if tag in ('a', 'button') else 0,
            'attrs':      self._current_attrs,
            'overflows_x': overflows_x,
            'overflows_y': overflows_y,
        })

        if tag in ('a', 'button'):
            self._link_id += 1

        self._y += h + MARGIN_Y_AFTER.get(tag, 2)
        self._current_tag = None

    def handle_data(self, data: str):
        if self._capture_text:
            stripped = data.strip()
            if stripped:
                self._text_buf.append(stripped)


class TLVGLCompiler:
    def compile(self, html: str, screen_w: int, screen_h: int) -> bytes:
        """Compila HTML a bytes TLVGL para la resolución dada.

        screen_w y screen_h son clampados a MAX_W × MAX_H.
        El linter imprime warnings a stderr pero no lanza excepciones.
        """
        screen_w = min(max(int(screen_w), 1), MAX_W)
        screen_h = min(max(int(screen_h), 1), MAX_H)

        parser = _LayoutParser(screen_w, screen_h)
        parser.feed(html)

        output = bytearray()
        # Cabecera obligatoria de página
        output.extend(struct.pack(">BH", TYPE_ABS_PAGE, 0))

        for el in parser.elements:
            tag = el['tag']
            x, y, w, h = el['x'], el['y'], el['w'], el['h']
            texto = el['texto']

            if tag in ('h1', 'h2', 'h3', 'p', 'span'):
                style = el['style']
                text_bytes = texto.encode('utf-8', errors='replace')
                payload = struct.pack(">HHHHB", x, y, w, h, style) + text_bytes
                output.extend(struct.pack(">BH", TYPE_ABS_TEXT, len(payload)) + payload)

            elif tag in ('a', 'button'):
                link_id = el['link_id'] & 0xFF
                text_bytes = texto.encode('utf-8', errors='replace')
                payload = struct.pack(">HHHHB", x, y, w, h, link_id) + text_bytes
                output.extend(struct.pack(">BH", TYPE_ABS_LINK, len(payload)) + payload)

            elif tag == 'input':
                attrs = el['attrs']
                action      = attrs.get('action', '')
                param       = attrs.get('name', '')
                placeholder = attrs.get('placeholder', '')
                str_payload = f"{action}\x00{param}\x00{placeholder}".encode('utf-8', errors='replace')
                payload = struct.pack(">HHHH", x, y, w, h) + str_payload
                output.extend(struct.pack(">BH", TYPE_ABS_INPUT, len(payload)) + payload)

        return bytes(output)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description="Compilador HTML → TLVGL (sin dependencias externas)")
    ap.add_argument("html_file", help="Ruta al archivo HTML")
    ap.add_argument("--w", type=int, default=MAX_W, dest="screen_w",
                    help=f"Ancho de pantalla en px (default: {MAX_W}, máx: {MAX_W})")
    ap.add_argument("--h", type=int, default=MAX_H, dest="screen_h",
                    help=f"Alto de pantalla en px (default: {MAX_H}, máx: {MAX_H})")
    args = ap.parse_args()

    html_path = Path(args.html_file)
    with open(html_path, "r", encoding="utf-8") as f:
        html_content = f.read()

    compiler = TLVGLCompiler()
    tlv_bytes = compiler.compile(html_content, args.screen_w, args.screen_h)

    out_path = html_path.with_suffix(".tlvgl")
    with open(out_path, "wb") as f:
        f.write(tlv_bytes)

    print(f"✅ '{html_path}' → '{out_path}' ({len(tlv_bytes)} bytes) "
          f"@ {args.screen_w}×{args.screen_h}px")
