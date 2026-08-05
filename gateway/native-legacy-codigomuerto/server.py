import socket
import os
import threading

def handle_client(conn, addr):
    print(f"[NativeServer] ESP32 conectado desde {addr}")
    try:
        # 1. Recibir petición (ignoramos el parseo complejo por ahora, siempre enviamos index)
        data = conn.recv(1024)
        if not data:
            return
            
        print(f"[NativeServer] Petición recibida:\n{data.decode('utf-8', errors='ignore')}")
        
        # 2. Leer archivo pre-compilado TLV
        tlv_path = os.path.join(os.path.dirname(__file__), "public", "index.tlv")
        
        if not os.path.exists(tlv_path):
            print("[NativeServer] Error: index.tlv no encontrado. Ejecuta compiler.py primero.")
            return
            
        with open(tlv_path, "rb") as f:
            tlv_data = f.read()
            
        # 3. Enviar TLV crudo al ESP32
        conn.sendall(tlv_data)
        print(f"[NativeServer] Enviados {len(tlv_data)} bytes de contenido nativo.")
        
    except Exception as e:
        print(f"[NativeServer] Error con {addr}: {e}")
    finally:
        conn.close()

def start_server():
    HOST = '0.0.0.0'
    PORT = 8081

    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        s.bind((HOST, PORT))
        s.listen()
        
        print("========================================")
        print(f"🚀 NATIVE SERVER ESP32 - Puerto {PORT}")
        print("========================================")
        print("Modo de uso: Conecta tu ESP32 al puerto 8081.")
        print("Este servidor transmite archivos .tlv pre-compilados.")
        
        try:
            while True:
                conn, addr = s.accept()
                threading.Thread(target=handle_client, args=(conn, addr)).start()
        except KeyboardInterrupt:
            print("\nShutting down Native Server...")

if __name__ == "__main__":
    start_server()
