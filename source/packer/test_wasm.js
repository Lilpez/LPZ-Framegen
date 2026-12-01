// Confere o psbc em WebAssembly contra o psbc nativo: mesmo SPIR-V + mesmos bindings tem que dar o MESMO codigo (byte a byte).
// uso (WSL): node packer/test_wasm.js <dir dos .spv> <dir de referencia com N.bin/N.meta> <binds.json> <dir de saida>
const fs = require('fs'), path = require('path');
const [spvDir, refDir, bindsFile, outDir] = process.argv.slice(2);
const binds = JSON.parse(fs.readFileSync(bindsFile, 'utf8'));
require(path.resolve(__dirname, 'web/lpz_psbc.js'))().then(m => {
  fs.mkdirSync(outDir, { recursive: true }); let ok = 0, dif = 0, fail = 0;
  for (const [id, types] of binds) {
    const spv = fs.readFileSync(path.join(spvDir, id + '.spv')); const cap = 1 << 20;
    const pS = m._malloc(spv.length), pO = m._malloc(cap), pM = m._malloc(12), nT = m.lengthBytesUTF8(types) + 1, pT = m._malloc(nT);
    m.HEAPU8.set(spv, pS); m.stringToUTF8(types, pT, nT);
    const n = m._lpz_compile(pS, spv.length, pT, pO, cap, pM);
    if (n <= 0) { fail++; console.log(id, 'FALHOU', n); continue; }
    const code = Buffer.from(m.HEAPU8.slice(pO, pO + n)), meta = Array.from(m.HEAPU32.subarray(pM >> 2, (pM >> 2) + 3)).join(' ') + '\n';
    fs.writeFileSync(path.join(outDir, id + '.bin'), code); fs.writeFileSync(path.join(outDir, id + '.meta'), meta);
    const rc = fs.readFileSync(path.join(refDir, id + '.bin')), rm = fs.readFileSync(path.join(refDir, id + '.meta'), 'utf8');
    if (rc.equals(code) && rm.trim() === meta.trim()) ok++; else { dif++; console.log(id, 'DIFERENTE', code.length, rc.length, meta.trim(), '|', rm.trim()); }
    m._free(pS); m._free(pO); m._free(pM); m._free(pT);
  }
  console.log('iguais', ok, 'diferentes', dif, 'falharam', fail);
});
