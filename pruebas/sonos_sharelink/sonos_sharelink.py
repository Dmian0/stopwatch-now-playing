#!/usr/bin/env python3
"""Experimento: ¿puede un Sonos reproducir una canción de Spotify mandada desde fuera de la app de Spotify?

Uso: python3 pruebas/sonos_sharelink/sonos_sharelink.py <IP de la coordinadora Sonos> <enlace o id de la canción>

Hace lo mismo que el plugin ShareLink de SoCo (https://github.com/SoCo/SoCo/blob/master/soco/plugins/sharelink.py):
agrega la canción a la cola del Sonos usando la cuenta de Spotify vinculada al Sonos y le da Play.
Resultado (2026-12-12): el Sonos la reproduce, pero Spotify NO se entera (no aparece en /me/player ni en la app),
así que el reloj no puede mostrarla. Ver README, sección Sonos.
"""
import sys, re, urllib.request
if len(sys.argv) != 3:
    sys.exit(__doc__)
IP = sys.argv[1]
TRACK = re.search(r"([A-Za-z0-9]{22})", sys.argv[2]).group(1)
def soap(path, svc, action, args):
    body=('<?xml version="1.0" encoding="utf-8"?><s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/" '
          's:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/"><s:Body>'
          f'<u:{action} xmlns:u="urn:schemas-upnp-org:service:{svc}:1">{args}</u:{action}></s:Body></s:Envelope>')
    req=urllib.request.Request(f"http://{IP}:1400{path}", data=body.encode(), headers={
        "Content-Type":'text/xml; charset="utf-8"', "SOAPACTION":f'"urn:schemas-upnp-org:service:{svc}:1#{action}"'})
    try:
        with urllib.request.urlopen(req, timeout=5) as r: return r.status, r.read().decode()
    except urllib.error.HTTPError as e: return e.code, e.read().decode()
def esc(s): return s.replace("&","&amp;").replace("<","&lt;").replace(">","&gt;").replace('"',"&quot;")
desc=urllib.request.urlopen(f"http://{IP}:1400/xml/device_description.xml",timeout=5).read().decode()
uid=re.search(r"<UDN>uuid:(RINCON_[^<]+)</UDN>",desc).group(1)
print("coordinadora:", uid[:12]+"…")
enc="spotify%3atrack%3a"+TRACK
for sn in (3079, 2311):
    meta=('<DIDL-Lite xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:upnp="urn:schemas-upnp-org:metadata-1-0/upnp/" '
          'xmlns:r="urn:schemas-rinconnetworks-com:metadata-1-0/" xmlns="urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/">'
          f'<item id="00032020{enc}" parentID="-1" restricted="true"><dc:title></dc:title>'
          '<upnp:class>object.item.audioItem.musicTrack</upnp:class>'
          f'<desc id="cdudn" nameSpace="urn:schemas-rinconnetworks-com:metadata-1-0/">SA_RINCON{sn}_X_#Svc{sn}-0-Token</desc>'
          '</item></DIDL-Lite>')
    st,r=soap("/MediaRenderer/AVTransport/Control","AVTransport","AddURIToQueue",
        f"<InstanceID>0</InstanceID><EnqueuedURI>{esc(enc)}</EnqueuedURI><EnqueuedURIMetaData>{esc(meta)}</EnqueuedURIMetaData>"
        "<DesiredFirstTrackNumberEnqueued>0</DesiredFirstTrackNumberEnqueued><EnqueueAsNext>1</EnqueueAsNext>")
    m=re.search(r"<FirstTrackNumberEnqueued>(\d+)",r); err=re.search(r"<errorCode>(\d+)",r)
    print(f"AddURIToQueue servicio {sn}: HTTP {st}", f"pista #{m.group(1)}" if m else f"error UPnP {err.group(1) if err else '?'}")
    if st==200 and m: break
else: sys.exit("El Sonos no aceptó la canción con ningún código de servicio")
n=m.group(1)
print("SetAVTransportURI:", soap("/MediaRenderer/AVTransport/Control","AVTransport","SetAVTransportURI",
      f"<InstanceID>0</InstanceID><CurrentURI>x-rincon-queue:{uid}#0</CurrentURI><CurrentURIMetaData></CurrentURIMetaData>")[0])
print("Seek a la pista:", soap("/MediaRenderer/AVTransport/Control","AVTransport","Seek",
      f"<InstanceID>0</InstanceID><Unit>TRACK_NR</Unit><Target>{n}</Target>")[0])
print("Play:", soap("/MediaRenderer/AVTransport/Control","AVTransport","Play","<InstanceID>0</InstanceID><Speed>1</Speed>")[0])
st,r=soap("/MediaRenderer/AVTransport/Control","AVTransport","GetPositionInfo","<InstanceID>0</InstanceID>")
t=re.search(r"&lt;dc:title&gt;(.*?)&lt;/dc:title&gt;",r); print("Sonos dice que suena:", t.group(1) if t else "(sin título)")
