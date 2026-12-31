"""Start the workbench. Serve Web Serial assets on loopback or use the optional lab adapter."""
from pathlib import Path
import runpy
import sys
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import webbrowser

root = Path(__file__).resolve().parent
if __name__ == '__main__':
    adapter = root/'private/reference/console.py'
    if '--lab' in sys.argv:
        sys.argv.remove('--lab')
        if not adapter.is_file():
            raise SystemExit('Local lab adapter unavailable. Use file mode.')
        runpy.run_path(str(adapter), run_name='__main__')
    else:
        if len(sys.argv)>1:
            raise SystemExit('File mode: python3 console.py')
        class Files(SimpleHTTPRequestHandler):
            def __init__(self,*args,**kwargs):
                super().__init__(*args,directory=str(root/'web'),**kwargs)
            def send_head(self):
                if self.path not in ('/', '/calibration.js', '/style.css', '/boot.png', '/reader.js', '/serial.js', '/install.js', '/releases.js', '/app.js', '/index.html'):
                    return self.send_error(404)
                return super().send_head()
        server=ThreadingHTTPServer(('127.0.0.1',0),Files)
        url='http://127.0.0.1:'+str(server.server_port)+'/'
        print(url,flush=True)
        webbrowser.open(url)
        server.serve_forever()
