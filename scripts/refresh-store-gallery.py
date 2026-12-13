#!/usr/bin/env python3
"""Stage unedited native screenshots and update the existing original banner designs."""
import argparse, base64, hashlib, json, re, subprocess, zipfile
from pathlib import Path
from native_identity import renderer_identity

def digest(data):return hashlib.sha256(data).hexdigest()
def write_json(path,value):path.write_text(json.dumps(value,ensure_ascii=False,indent=2)+'\n')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pbw',type=Path)
    parser.add_argument('emery',type=Path)
    parser.add_argument('gabbro',type=Path)
    parser.add_argument('--upload-pbw',type=Path,help='Final PBW after embedding the captured editor previews')
    args=parser.parse_args()
    root=Path(__file__).resolve().parents[1]
    store=root/'store'
    archive_sha=digest(args.pbw.read_bytes())
    version=json.loads((root/'package.json').read_text())['version']
    assert version=='1.0.5'
    listing=json.loads((store/'listing.json').read_text())
    artwork=json.loads((store/'artwork-provenance.json').read_text())
    art_files={};banners={};captures={};renderers={}
    screenshots={}
    with zipfile.ZipFile(args.pbw) as archive:
        assert json.loads(archive.read('appinfo.json'))['versionLabel']==version
        for platform,directory in [('emery',args.emery),('gabbro',args.gabbro)]:
            summary=json.loads((directory/'report.json').read_text())
            assert summary['sha256']==archive_sha and summary['platform']==platform
            native=archive.read(platform+'/pebble-app.bin')
            resources=archive.read(platform+'/app_resources.pbpack')
            renderers[platform]=renderer_identity(native,resources)
            folder=directory/'store-gallery'
            source_paths=sorted(folder.glob('*.png'))
            assert len(source_paths)==5
            screenshots[platform]=[]
            for src in source_paths:
                name=f'{platform}-105-{src.name}'
                raw=src.read_bytes()
                (store/name).write_bytes(raw)
                screenshots[platform].append(name)
                captures[name]={'platform':platform,'sha256':digest(raw),
                    'source':'native emulator; synthetic settings and provider data'}
            assert len({captures[name]['sha256'] for name in screenshots[platform]})==5
            hero=screenshots[platform][0]
            prev=(store/(platform+'-family-banner.svg')).read_text()
            svg,n=re.subn(r'href="data:image/png;base64,[A-Za-z0-9+/=]+"',
                'href="data:image/png;base64,'+base64.b64encode((store/hero).read_bytes()).decode()+'"',prev)
            assert n==1
            base=platform+'-105-family-banner'
            vector=store/(base+'.svg');image=store/(base+'.png')
            vector.write_text(svg)
            subprocess.run(['inkscape',str(vector),'-o',str(image),'--export-width=720','--export-height=320'],check=True)
            art_files.update({p.name:digest(p.read_bytes()) for p in (vector,image)})
            source_record=artwork['banners'][platform]
            banners[platform]={**source_record,'file':image.name,'screenshot':hero,
                               'screenshotSha256':captures[hero]['sha256']}
    artwork.update(files=art_files,banners=banners,
                   screenshotPolicy='Unaltered current native emulator PNGs with synthetic demonstration data.')
    write_json(store/'artwork-provenance.json',artwork)
    listing.update(version=version,screenshots=screenshots,
          banners={p:record['file'] for p,record in banners.items()},
          publication_rule_checked_on='2026-12-11',
          upload_map_file='upload-map.json',
          remaining_publication_gates=[
              'Confirm authenticated Developer Dashboard has no 1.0.5 draft before creating the release.',
              'Recommended final smoke test: in-place upgrade and custom-font motion on a physical watch.',
              'Submit only with explicit authorization; verify the live PBW hash and both supported platforms.'],
          store_submission_scope='Local, audited handoff. No draft upload or publication; prepare version 1.0.5 for the existing Dynamic listing.')
    listing.pop('review_acceptance',None)  # Previous version's acceptance is not approval of this version.
    write_json(store/'listing.json',listing)
    write_json(store/'capture-provenance.json',{'version':version,'nativePixelsModified':False,
        'capturePbwSha256':archive_sha,'renderer':renderers,'screenshots':captures})
    final=args.upload_pbw or args.pbw
    with zipfile.ZipFile(final) as archive:
        manifest=json.loads(archive.read('appinfo.json'))
        assert manifest['versionLabel']==version and manifest['uuid']==listing['uuid']
        for platform,expected in renderers.items():
            assert renderer_identity(archive.read(platform+'/pebble-app.bin'),
                archive.read(platform+'/app_resources.pbpack'))==expected
    mapping = {'name':listing['name'],'version':version,'uuid':listing['uuid'],
        'storeUrl':'https://apps.repebble.com/dynamic_5db601a9303a4eb7baa90331',
        'releaseNotes':listing['release_notes_file'],'description':listing['description_file'],
        'screenshotsInUploadOrder':screenshots,'platformBanners':listing['banners'],
        'currentPublicVersion':'1.0.4','pbw':final.name,'pbwSha256':digest(final.read_bytes()),
        'uploadAction':'New Release in the existing listing; keep Publish Immediately unchecked if staging a draft.',
        'captureProvenance':'capture-provenance.json'}
    write_json(store/'upload-map.json',mapping)

if __name__=='__main__':main()
