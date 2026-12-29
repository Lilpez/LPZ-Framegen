/* (50) GANCHO DO ENVIO DE LISTAS (sceAgcDriverSubmitDcb do jogo, GOT GB_GOT_SUBMIT).
 * Codigo (sub.c) e dados vivem no fim da area de passagem (stg + MH_SUB_OFF), que o injetor torna executavel.
 * Fase 1 (diagnostico): cada lista que o jogo envia e percorrida (com as sub-listas chamadas por IB) procurando
 *   - descritores de imagem dos vetores do jogo (quem LE os vetores no quadro);
 *   - a inicializacao da memoria dos vetores (buffer V# em COMPUTE_USER_DATA_0 = 0x240) = memoria temporaria trocando de dono.
 * Nada e alterado na lista. */
#pragma once
#include <stdint.h>
#define MH_SUB_OFF   0xF0000ULL            /* stg + 0xF0000: codigo (ate 0x6000) e depois os dados */
#define MH_SUB_DATA  0xF6000ULL
#define MH_STG_XFER  0xF0000ULL            /* o que sobra para as copias do injetor */
#define MH_SUBMIT_GOT (0x400000ULL + GB_GOT_SUBMIT)   /* sceAgcDriverSubmitDcb (NID UglJIZjGssM) */
#define MH_ACB_GOT    (0x400000ULL + GB_GOT_ACB)   /* sceAgcDriverSubmitAcb (NID gSRnr79F8tQ) */
#define MH_SHR_GOT    (0x400000ULL + GB_GOT_SHR)   /* (52) sceAgcCbSetShRegisterRangeDirect(cb, reg, valores, n): o motor grava os registradores por aqui */
#define SUB_RING 64
#define SUB_MARK 8
struct sub_ent {
  uint64_t frame;                 /* s->calls na hora do envio (trocas de tela ja feitas) */
  uint64_t words;                 /* endereco da lista enviada */
  uint32_t count, total;          /* palavras da lista; palavras percorridas com as sub-listas */
  uint32_t ndesc, ninit, nib, nbad;   /* descritores dos vetores; inicializacoes da memoria; IBs seguidas; pacotes estranhos */
  uint32_t desc_pos[SUB_MARK], init_pos[SUB_MARK];   /* posicao (palavras percorridas) dos primeiros achados */
  uint32_t last_desc, last_disp;  /* ultima posicao com descritor dos vetores; ultimo DISPATCH/DRAW antes dela + depois */
  uint32_t ndisp, pad;
  uint64_t raw[4];                /* (51f) a estrutura que o jogo passou, crua */
};
struct sub_area {
  uint64_t magic;                 /* SUB_MAGIC quando o injetor preencheu */
  uint64_t fn_orig;               /* sceAgcDriverSubmitDcb de verdade */
  uint32_t on, vec_w0;            /* on: 1 = percorrer; vec_w0 = palavra 0 do descritor dos vetores (base >> 8) */
  uint32_t vb_lo, vb_hi;          /* base dos vetores (bytes): parte baixa / alta (V# do buffer) */
  uint64_t n;                     /* envios vistos */
  uint64_t max_words;             /* limite por envio (seguranca) */
  struct sub_ent ring[SUB_RING];
  uint64_t acb_fn, acb_n, acb_last[6];
  uint64_t lo, hi;                /* (51g) faixa legivel (mapa do processo) onde as listas podem ser percorridas alem da contagem */
  uint32_t nchain, pad2;
  /* (52) reinicializacao da memoria dos vetores vista na GRAVACAO (CPU): sceAgcCbSetShRegisterRangeDirect(reg 0x240, V# dos vetores) */
  uint64_t shr_fn, shr_calls, shr_hits, shr_frame_last, shr_cb[6];
  uint32_t shr_reg_last, shr_n_last, shr_per_frame[16], shr_hit_idx[16], shr_cur, shr_hit_cur;
  uint64_t shr_frame;   /* (51f) sceAgcDriverSubmitAcb: original, chamadas, ultimos argumentos */
  /* (53) COPIA DOS VETORES: no reinicio da memoria (o fim da vida dos vetores no quadro), antes de o jogo gravar o V#,
   * entram pacotes DMA_DATA (CP DMA via L2, CP_SYNC) na propria lista do jogo copiando os vetores (dados + metadados de
   * compressao, mesma distancia) para a nossa area; o XRS le a copia. cp_want: 1 = o gancho aloca a area; 2 = copiar; 3 = parou (cursor estranho) */
  uint64_t cp_va, cp_size, cp_src, cp_dst, cp_len, cp_msrc, cp_mdst, cp_mlen;
  uint64_t cp_n, cp_skip, cp_frame, cp_badcur;
  int64_t cp_phys; int32_t cp_rc, cp_want;
  uint64_t cp_size2, cp_align; int32_t cp_rc2, cp_async;   /* (53b) 2a tentativa: tamanho justo, alinhamento de 64 KiB; (RC3) cp_async (era cp_pad): 1 = DMA_DATA sem CP_SYNC */
  uint64_t cp_mark;   /* (53d) endereco GPU onde um WRITE_DATA depois das copias grava o quadro: prova que a GPU executou */
  /* (53e) o reinicio e o COMECO da vida dos vetores (53d: a GPU copia, mas antes de o jogo escrever). A copia vai K chamadas depois,
   * NA MESMA LISTA (mesmo objeto cb): as passadas que escrevem/leem os vetores vem depois nela. O injetor varre K. */
  uint64_t hit_cb; uint32_t after, after_last, cp_k, cp_kdone;
  /* (53f) GRAVACAO da lista do reinicio: 1 quadro (do reinicio ao proximo) de chamadas {reg, n, valor 0, posicao} em stg + rec_buf_off.
   * rec_on: 1 = pedido (comeca no proximo reinicio), 2 = gravando, 3 = pronto. O injetor nao faz upload enquanto grava. */
  uint32_t rec_on, rec_n, rec_max, rec_pad; uint64_t rec_buf;
  /* (53g) MARCADOR FIXO: as passadas que usam os vetores tem o descritor (T#) deles numa tabela no fim do bloco da lista (dados
   * embutidos); o motor passa o ponteiro da tabela nos registradores. Cada chamada com ponteiro para dentro da faixa legivel
   * e olhada (64 palavras); achou o T# dos vetores = referencia. A copia vai na chamada seguinte da mesma lista depois da
   * referencia numero ref_r do quadro (contado a partir do reinicio). ref_r = 0: copia desligada. */
  uint32_t ref_n, ref_last_n, ref_r, ref_done; uint64_t pend_cb, ref_scans;
  uint64_t ref_cb[16]; uint32_t ref_reg[16], ref_pos[16];
  /* (RC19) ref_probe = 1: the search counts every reference of the frame (up to 16) while the copy stays after reference ref_r:
   * the injector reads the real count while the copy sits on a lower reference (the search alone stops at ref_r) */
  uint32_t ref_probe, ref_probe_pad;
  /* (RC24, tune gancho 1) the fast hook (sub_new). q: everything a call reads, one cache line, written only by the injector, at the
   * reset (once per frame) and at each reference found (up to 16 per frame): never per call. r, lim, flt, lo and hi are latched at the
   * reset. n = references found in this frame; the search runs only while n < lim. pend: list waiting for the copy (0 = none). */
  _Alignas(64) struct { uint64_t pend, fn, lo, hi; uint32_t n, lim, r, flt, vb_lo, vb_hi, vec_w0, pad; } q;
  _Alignas(64) uint32_t flt_on, out_n, out_reg, qpad;   /* flt_on: only compute user-data registers may hold a reference; out_n: references seen outside them while the filter was off */
  /* (RC24) cost sample: for 0.5 s every 10 s the GOT points at sub_meas, which counts the calls of each thread in its own cache line and
   * times 1 of 64 (rdtsc): hook + game function in tot, game function alone (sub_org) in org, the clock itself in ovh */
  _Alignas(64) struct { uint64_t target, real; } m;
  _Alignas(64) struct sub_slot { uint64_t tid, calls, armed, t_org, n, tot, org, ovh; } slot[32];
};
/* (RC24) rhythm: the anti-lag decided per frame on the flip thread, and what each stage of the game takes. At stg + MH_RIT_DATA.
 * The anti-lag sleeps on the game's logic thread before its first pad read of the frame. When the logic needs nearly the whole frame the
 * sleep itself makes the frame longer than two vsyncs; so in automatic mode it goes to 0 at the first signs of that (frames longer
 * than 33.7 ms adding up, or the limiter's wait almost gone) and comes back 1 ms at a time after a calm period that doubles on every failure. */
#define MH_RIT_DATA 0xF9300ULL
struct rit_fr { uint32_t dt, wait, al, lper, lcpu, fcpu, over, pend; };   /* us: frame to frame, limiter wait asked, anti-lag slept, logic period, CPU time of the logic and flip threads, limiter wait beyond what was asked */
struct rit {
  uint64_t magic, fn_clock;             /* clock_gettime of the game (thread CPU time); 0 = not measured */
  uint32_t t_ms, al_max; int32_t aut; uint32_t i;   /* rdtsc per ms; injector: limit in us and automatic on; i: frames written to fr */
  uint32_t al, acc, low, good, need, hold, full, since, cuts, ups;   /* automatic: us in use and its counters (frames) */
  uint64_t p_tid, p_tsc, p_cpu, f_cpu; uint32_t p_slept, lper, lcpu, nfast;
  uint64_t fl_full, fl_fast;   /* floor (rdtsc) when automatic: fast while the queue is at or under the limiter's target, full otherwise; fl_fast 0 = the injector's value stays. nfast: frames on the fast one */
  struct rit_fr fr[64];
};
#define RIT_MAGIC 0x3152544952ULL
#define SUB_MAGIC 0x3142555344435053ULL   /* "SPCDSUB1" */
