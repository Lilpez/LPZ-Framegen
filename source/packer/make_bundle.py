"""LPZ Lossless Builder: junta o que a pagina precisa (os scripts que montam o pipe e os NOSSOS shaders ja compilados -
Guard, mascara, blur, menu, contador) num zip embutido em web/lpz_bundle.js. Nada do Lossless entra aqui: os shaders dele
saem do Lossless.dll do proprio jogador, dentro do navegador. Rodar na pasta fg_base depois de build_base.sh/build_private.sh."""
import zipfile, io, base64, os, hashlib
arqs = [l.strip() for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'arquivos_lidos.txt')) if l.strip() and not l.startswith('..') and not l.startswith('lsfg/spv')]
arqs += ['lsfg/mklsfg.py', 'lsfg/binds.py', 'lsfg/spvinfo.py', 'lsfg/cache2bin.py']
arqs += ['mihawk/menu.bin', 'mihawk/menu.cache', 'mihawk/menu.txt']  # pure LSFG uses the text menu
arqs = [a for a in arqs if a != 'lsfg/extract.py']
buf = io.BytesIO()
with zipfile.ZipFile(buf, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for a in sorted(set(arqs)):
        z.writestr(zipfile.ZipInfo(a, (2026, 1, 1, 0, 0, 0)), open(a, 'rb').read(), zipfile.ZIP_DEFLATED)
    ex = 'lsfg/extract.py' if os.path.exists('lsfg/extract.py') else '../fg/lsfg/extract.py'   # (no repositorio publico fica em lsfg/)
    z.writestr(zipfile.ZipInfo('lsfg/extract.py', (2026, 1, 1, 0, 0, 0)), open(ex, 'rb').read(), zipfile.ZIP_DEFLATED)
b = buf.getvalue()
abi = [l for l in open('lsfg/lsfg_types.h') if 'define LPZ_PACK_ABI' in l][0].split()[2].rstrip('u')
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'web'); os.makedirs(OUT, exist_ok=True)
open(os.path.join(OUT, 'lpz_bundle.js'), 'w', newline='\n').write(
    '/* gerado por packer/make_bundle.py - nao editar */\nconst LPZ_BUNDLE_ABI = %s;\nconst LPZ_BUNDLE_ID = "%s";\nconst LPZ_BUNDLE_B64 = "%s";\n' % (abi, hashlib.sha256(b).hexdigest()[:12], base64.b64encode(b).decode()))
print(len(set(arqs)) + 1, 'arquivos,', len(b), 'bytes no zip, abi', abi)
