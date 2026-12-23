"""A made-up router with UPnP, for tests: router.py [outside address] [seconds]. MKD_ROUTER=http://127.0.0.1:5432/d.xml has the game use it. Says what it is asked."""
import http.server, re, sys, threading
outside = sys.argv[1] if len(sys.argv) > 1 else '9.9.9.9'; W = 'urn:schemas-upnp-org:service:WANIPConnection:1'
D = f'''<?xml version="1.0"?><root xmlns="urn:schemas-upnp-org:device-1-0"><specVersion><major>1</major><minor>0</minor></specVersion><device><deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType><deviceList><device><deviceType>urn:schemas-upnp-org:device:WANDevice:1</deviceType><serviceList><service><serviceType>urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1</serviceType><controlURL>/c</controlURL><eventSubURL>/e</eventSubURL><SCPDURL>/s</SCPDURL></service></serviceList><deviceList><device><deviceType>urn:schemas-upnp-org:device:WANConnectionDevice:1</deviceType><serviceList><service><serviceType>{W}</serviceType><controlURL>/ip</controlURL><eventSubURL>/e</eventSubURL><SCPDURL>/s</SCPDURL></service></serviceList></device></deviceList></device></deviceList></device></root>'''
class H(http.server.BaseHTTPRequestHandler):
    def answer(self, body):
        self.send_response(200); self.send_header('Content-Length', str(len(body))); self.send_header('Content-Type', 'text/xml'); self.end_headers(); self.wfile.write(body.encode())
    def do_GET(self): self.answer(D)
    def do_POST(self):
        body = self.rfile.read(int(self.headers['Content-Length'])).decode(); action = self.headers['SOAPAction'].strip('"').split('#')[1]
        print(action, re.findall(r'<New(\w+)[^>]*>([^<]*)<', body), flush=True)
        more = {'GetExternalIPAddress': f'<NewExternalIPAddress>{outside}</NewExternalIPAddress>', 'GetStatusInfo': '<NewConnectionStatus>Connected</NewConnectionStatus><NewUptime>1</NewUptime><NewLastConnectionError></NewLastConnectionError>'}.get(action, '')
        self.answer(f'<?xml version="1.0"?><s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/"><s:Body><u:{action}Response xmlns:u="{W}">{more}</u:{action}Response></s:Body></s:Envelope>')
    def log_message(self, *a): pass
s = http.server.ThreadingHTTPServer(('127.0.0.1', 5432), H)
threading.Timer(float(sys.argv[2]) if len(sys.argv) > 2 else 60, s.shutdown).start(); s.serve_forever()
