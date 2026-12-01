"""Ajustes no opengnm-psbc (Mesa embutido) para compilar com o Emscripten (alvo web). Nenhum muda a geracao de codigo:
sao todos de sistema operacional. Rodar dentro da copia do psbc (psbc_wasm), uma vez, antes do build_wasm.sh."""
import os
def troca(p, a, b):
    s = open(p).read()
    if b in s: return
    assert s.count(a) == 1, (p, a[:60]); open(p, 'w').write(s.replace(a, b))
# 1) checagem de layout feita para ponteiros de 64 bits (no alvo web sao 32)
a = '_Static_assert(offsetof(nir_intrinsic_instr, intrinsic) == 56,\n               "PSBC/Mesa NIR layout mismatch");'
troca('libpsbc/psbc_compile.c', a, '#ifndef __EMSCRIPTEN__\n' + a + '\n#endif')
# 2) std::move_backward sem o include (a libc++ do Emscripten exige)
s = open('src/amd/compiler/aco_util.h').read()
if '#include <algorithm>' not in s: open('src/amd/compiler/aco_util.h', 'w').write('#include <algorithm>\n' + s)
# 3) vigia de arquivos (inotify/eventfd nao existem no navegador; o psbc nao usa)
open('src/util/os_file_notify.c', 'w').write(
    '/* LPZ (alvo web): sem vigia de arquivos. */\n#include "os_file_notify.h"\n#include <stddef.h>\n'
    'os_file_notifier_t os_file_notifier_create(const char *path, os_file_notify_cb cb, void *data, const char **error_str) { (void)path; (void)cb; (void)data; if (error_str) *error_str = "not supported"; return NULL; }\n'
    'void os_file_notifier_destroy(os_file_notifier_t notifier) { (void)notifier; }\n')
# 4) prioridade de thread e deteccao de CPU especificas de Linux
troca('src/util/u_queue.c', '#if defined(__linux__)\n   if (queue->flags & UTIL_QUEUE_INIT_USE_MINIMUM_PRIORITY) {',
      '#if defined(__linux__) && !defined(__EMSCRIPTEN__)\n   if (queue->flags & UTIL_QUEUE_INIT_USE_MINIMUM_PRIORITY) {')
troca('src/util/u_cpu_detect.c', '#if DETECT_OS_LINUX\n#include <sys/auxv.h>', '#if DETECT_OS_LINUX && !defined(__EMSCRIPTEN__)\n#include <sys/auxv.h>')
print('psbc ajustado para o alvo web')
