import os
import sys
import json
from playwright.sync_api import sync_playwright

# Importar el codificador existente
sys.path.append(os.path.join(os.path.dirname(__file__), '..', 'server'))
from encoder import encode_elements_to_tlv

def compile_html_to_tlv(html_path):
    print(f"[Compiler] Analizando layout de {html_path}...")
    
    # Resolver ruta absoluta para Playwright
    abs_path = os.path.abspath(html_path)
    file_url = f"file://{abs_path}"

    with sync_playwright() as p:
        browser = p.chromium.launch(headless=True)
        # Pantalla exacta del ESP32
        context = browser.new_context(
            viewport={"width": 320, "height": 480}
        )
        page = context.new_page()
        page.goto(file_url, wait_until="networkidle")
        
        # Inyectar el mismo script extractor de coordenadas
        js_script = """
        () => {
            const elements = [];
            let linkId = 1;
            
            function isVisible(el) {
                const style = window.getComputedStyle(el);
                return style.display !== 'none' && style.visibility !== 'hidden' && style.opacity !== '0';
            }
            
            const textNodes = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT, null, false);
            let node;
            while (node = textNodes.nextNode()) {
                const text = node.nodeValue.trim();
                if (text.length === 0) continue;
                
                const parent = node.parentElement;
                if (!parent || !isVisible(parent)) continue;
                if (['SCRIPT', 'STYLE', 'NOSCRIPT'].includes(parent.tagName)) continue;
                
                const rect = parent.getBoundingClientRect();
                if (rect.width === 0 || rect.height === 0) continue;
                
                let isLink = false;
                let action = "";
                let curr = parent;
                while (curr && curr !== document.body) {
                    if (curr.tagName === 'A' && curr.href) {
                        isLink = true;
                        action = curr.getAttribute('href');
                        break;
                    }
                    curr = curr.parentElement;
                }
                
                const w = Math.round(rect.width * 1.2);
                const h = Math.round(rect.height);
                
                if (isLink) {
                    elements.push({
                        type: 'link',
                        x: Math.round(rect.left),
                        y: Math.round(rect.top),
                        w: w,
                        h: h,
                        text: text.substring(0, 50),
                        action: action,
                        link_id: linkId++
                    });
                } else {
                    let styleFlag = 0;
                    const fw = window.getComputedStyle(parent).fontWeight;
                    if (fw === 'bold' || parseInt(fw) >= 600) styleFlag |= 1;
                    
                    elements.push({
                        type: 'text',
                        x: Math.round(rect.left),
                        y: Math.round(rect.top),
                        w: w,
                        h: h,
                        text: text.substring(0, 50),
                        style: styleFlag
                    });
                }
            }
            
            const inputs = document.querySelectorAll('input, textarea');
            inputs.forEach(input => {
                if (!isVisible(input)) return;
                const rect = input.getBoundingClientRect();
                if (rect.width === 0 || rect.height === 0) return;
                
                elements.push({
                    type: 'input',
                    x: Math.round(rect.left),
                    y: Math.round(rect.top),
                    w: Math.round(rect.width * 1.2),
                    h: Math.round(rect.height),
                    name: input.name || input.id || "input",
                    action: input.form ? input.form.getAttribute('action') : "",
                    placeholder: input.placeholder || "Escribir..."
                });
            });
            
            return elements;
        }
        """
        
        elements = page.evaluate(js_script)
        browser.close()
        
    print(f"[Compiler] Se extrajeron {len(elements)} elementos visuales.")
    
    # Compilar a TLV Binario
    tlv_binary = encode_elements_to_tlv(elements)
    
    # Guardar archivo .tlv
    output_path = html_path.rsplit('.', 1)[0] + ".tlv"
    with open(output_path, 'wb') as f:
        f.write(tlv_binary)
        
    print(f"[Compiler] ¡Compilado exitosamente! Archivo binario generado: {output_path} ({len(tlv_binary)} bytes)")
    return output_path

if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Uso: python compiler.py <archivo.html>")
        sys.exit(1)
        
    html_file = sys.argv[1]
    if not os.path.exists(html_file):
        print(f"Error: No se encontró el archivo {html_file}")
        sys.exit(1)
        
    compile_html_to_tlv(html_file)
