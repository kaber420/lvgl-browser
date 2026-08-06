# Uso de OpenCode vía CLI

Para iniciar OpenCode desde la terminal (CLI) usando un modelo gratuito específico de la plataforma, debes usar la bandera `-m` o `--model` seguida del nombre del modelo.

### Sintaxis

Para abrir la interfaz interactiva con un modelo específico:
```bash
opencode -m <modelo>
```

Para enviarle una instrucción directa sin abrir la interfaz interactiva (ideal para agentes):
```bash
opencode run -m <modelo> "Tu instrucción aquí"
```
**Nota crucial para Agentes:** Al usar el subcomando `run`, OpenCode no abre la interfaz de texto (TUI) ni se queda atascado pidiendo configuraciones de cuenta (`/connect`). Solo procesa la instrucción, imprime la respuesta en la salida estándar (`stdout`) y finaliza, haciéndolo 100% automatizable.

### Ejemplos (Modelos Gratuitos Disponibles)

Puedes utilizar cualquiera de los siguientes modelos gratuitos provistos por OpenCode:

```bash
opencode -m opencode/deepseek-v4-flash-free
```
```bash
opencode -m opencode/nemotron-3-ultra-free
```
```bash
opencode -m opencode/big-pickle
```
```bash
opencode -m opencode/laguna-s-2.1-free
```
```bash
opencode -m opencode/ling-3.0-flash-free
```
```bash
opencode -m opencode/mimo-v2.5-free
```
```bash
opencode -m opencode/north-mini-code-free
```

Esto iniciará directamente la interfaz de OpenCode utilizando el modelo gratuito seleccionado, saltándose menús adicionales.

---

# Reglas de Flujo de Trabajo y Modificación de Código

- **Autorización Explícita Obligatoria:** Todo cambio en el código o en la estructura del proyecto requiere una autorización explícita y directa por parte del usuario.
- **Planificación Previa:** Nada de editar código a ciegas. Todo cambio, por más pequeño que sea, se debe planear detalladamente.
- **Especificación Clara:** Antes de escribir o modificar código, el agente y el usuario deben acordar y establecer claramente la especificación de lo que se busca lograr en los planes o borradores.
- **Ubicación de Planes y Borradores:** Siempre que el usuario solicite crear un plan, documento o borrador, el agente deberá guardarlo automáticamente dentro de un directorio llamado `drafts/` en la raíz del proyecto.
