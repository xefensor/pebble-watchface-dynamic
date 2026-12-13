"""Verify every embedded preview against the exact platform's reviewed renderer."""
import base64
import hashlib
import json
import re
import struct
from native_identity import renderer_identity

def audit_stage_previews(root, version):
    path = root / 'src/pkjs/settings-preview-stage.js'
    data = json.loads(re.search(r'module\.exports = (.*);\s*\Z', path.read_text()).group(1))
    keys = {f'{scene}-{clock}-{theme}' for scene in ('idle','music','timer',
             'notification','notification-summary','timeline') for clock in (12,24)
             for theme in ('light','dark')}
    result = {}
    for platform, dims, record in [('emery',(200,228),data),('gabbro',(260,260),data['round'])]:
        native = root / 'build' / platform
        renderer = renderer_identity((native/'pebble-app.bin').read_bytes(),
                                     (native/'app_resources.pbpack').read_bytes())
        if record['version'] != version or record['source']['nativeRendererIdentity'] != renderer:
            raise ValueError(f'{platform}: preview gallery belongs to another renderer')
        frames = record['frames']
        if set(frames) != keys:
            raise ValueError(f'{platform}: incomplete preview matrix')
        hashes = set()
        for key, frame in frames.items():
            prefix = 'data:image/png;base64,'
            if not frame['src'].startswith(prefix):
                raise ValueError(f'{key}: expected embedded PNG')
            png = base64.b64decode(frame['src'][len(prefix):],validate=True)
            fingerprint = hashlib.sha256(png).hexdigest()
            if fingerprint != frame['sha256'] or fingerprint in hashes:
                raise ValueError(f'{key}: image checksum differs or duplicated')
            hashes.add(fingerprint)
            if png[:16] != b'\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR' or struct.unpack_from('>2I',png,16) != dims:
                raise ValueError(f'{key}: wrong canvas')
            for region in frame['preserve']:
                x,y,w,h = (region[k] for k in ('x','y','width','height'))
                if x < 0 or y < 0 or w <= 0 or h <= 0 or x+w > dims[0] or y+h > dims[1]:
                    raise ValueError(f'{key}: color-preservation region is outside the watch')
        result[platform] = {'samples':len(hashes),'nativeRendererIdentityMatches':True}
    return result
