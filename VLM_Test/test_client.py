import base64
import json
import threading
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))
from models.ollama_client import OllamaClient

seen = {}

class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == '/api/version':
            body = {'version': '0.0-test'}
        elif self.path == '/api/tags':
            body = {'models': [{'name': 'qwen3-vl:2b-instruct', 'size': 1234}]}
        else:
            self.send_error(404)
            return
        data = json.dumps(body).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        length = int(self.headers.get('Content-Length', '0'))
        payload = json.loads(self.rfile.read(length))
        seen.update(payload)
        body = {'message': {'content': '{"task":"test","ok":true}'}, 'total_duration': 1_500_000_000, 'load_duration': 300_000_000, 'eval_count': 8}
        data = json.dumps(body).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *_):
        pass

server = HTTPServer(('127.0.0.1', 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
try:
    client = OllamaClient(f'http://127.0.0.1:{server.server_port}')
    assert client.version() == '0.0-test'
    assert client.list_models()[0]['name'] == 'qwen3-vl:2b-instruct'
    image = ROOT / 'test_images' / 'internal_hinge' / 'hinge_01_book065_pdf078.png'
    result = client.chat('qwen3-vl:2b-instruct', image, 'test prompt')
    assert result['content'] == '{"task":"test","ok":true}'
    assert result['total_seconds'] == 1.5
    assert seen['model'] == 'qwen3-vl:2b-instruct'
    assert seen['messages'][0]['content'] == 'test prompt'
    decoded = base64.b64decode(seen['messages'][0]['images'][0])
    assert decoded[:8] == b'\x89PNG\r\n\x1a\n'
    print('PASS: version, model listing, image payload, chat response parsing')
finally:
    server.shutdown()
