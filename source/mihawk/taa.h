/* Copyright (C) 2026 LPZ - SPDX-License-Identifier: GPL-3.0-or-later */
/* (TEST93-TAA) MEDICAO DO UPSCALER DO JOGO - dados partilhados entre a rotina dentro do jogo (taa.c) e o injetor (taa_hook.h).
 *
 * Credito (GPL): os FATOS abaixo sobre o upscaler do jogo 01.002.001 vem do ViceFX / ps5-mvfg (Sword), arquivos
 * native/m3b3/mvview.inc e native/m3b3/fsr4/fsr4_f2.inc: o ponteiro do upscaler ativo, a vtable, a posicao 13 = "apply" e o
 * endereco original dela; os 6 argumentos (a = 7 imagens devolvidas, b = o upscaler, c = entradas); as entradas c+0x00 cor de
 * render, c+0x08 profundidade, c+0x28 vetores, c+0x3d corte de camera, c+0x48 campo de visao; no upscaler b+0x58..+0x88 as 7
 * imagens (o apply gira), b+0xf8/+0xfc o jitter depois do apply, b+0x1c8 contador mod b+0x1c0; o descritor de 32 bytes de uma
 * imagem em obj -> +8 -> +0x28 -> +0x18. Nenhum codigo foi copiado: so enderecos e deslocamentos. */
#pragma once
#include <stdint.h>
#define TAA_ACTIVE   (0x400000ULL + GB_TAA_ACTIVE)             /* ponteiro para o upscaler ativo */
#define TAA_VT       (0x400000ULL + GB_TAA_VT)             /* vtable do upscaler (o que a build 01.002.001 usa) */
#define TAA_VT_SLOT  (TAA_VT + 13ULL * 8ULL)                  /* posicao 13 = apply */
#define TAA_ORIG     (0x400000ULL + GB_TAA_APPLY)             /* o apply original */
#define MH_TAA_DATA  0xFA000ULL                               /* stg + 0xFA000: struct taa_area (depois dos dados do sub.h) */
#define TAA_MAGIC    0x3141415441545A4CULL                    /* "LZTATAA1" */
#define TAA_NCAP 16                                           /* quadros seguidos por captura */
#define TAA_NREC (TAA_NCAP + 4)                               /* 0..15 = captura; 16..19 = anel da fase de aprendizado */
#define TAA_NLUT 16
#define TAA_LIST_SLOT 0x400u                                  /* bytes por lista de captura (2 por quadro: buffer de tela 0 / 1) */
struct taa_rec {
  uint64_t seq;            /* numero da chamada, gravado por ultimo (0 = registro sendo escrito) */
  uint64_t tsc, a, b, c;   /* relogio (rdtsc) e os 3 primeiros argumentos */
  uint64_t in[22];         /* c[0..21] ANTES do apply (c+0x00..+0xaf) */
  uint64_t pre[7], res[7]; /* b+0x58..+0x88 antes do apply; a[0..6] depois (as 7 imagens devolvidas) */
  uint32_t bf[48];         /* b+0x40..+0xff DEPOIS do apply (jitter = bf[46], bf[47]) */
  uint32_t bt[16];         /* b+0x190..+0x1cf DEPOIS do apply (bt[12] = modulo +0x1c0, bt[14] = contador +0x1c8) */
  uint32_t armed, miss;    /* armed = k + 1 quando a lista da GPU deste quadro foi pedida; miss: bit i = objeto i fora da tabela */
  uint32_t pad[2];
};
struct taa_lut { uint64_t obj; uint32_t d[8]; };   /* objeto de imagem do jogo -> descritor de 32 bytes (resolvido de FORA pelo injetor) */
struct taa_area {
  uint64_t magic;
  uint32_t on, mode;       /* on 0 = so repassa; mode 1 = aprender (anel 16..19), 2 = capturar (registros 0..cap_n-1), 3 = terminou */
  uint64_t calls;
  uint32_t cap_n, cap_k;
  uint32_t gpu, nlut;      /* gpu 1 = gravar a tabela do quadro e pedir a lista (s->taa_arm) */
  uint64_t tables;         /* tabela do quadro 0 (memoria do pipe); quadro k em tables + k * tbl_sz */
  uint32_t tbl_sz, tbl_off[4];   /* bytes: onde vao os T# de cor, profundidade, vetores e saida do TAA dentro da tabela */
  uint32_t mem_done;
  uint64_t fn_dmsize, fn_avail_dm, fn_avail_flex;   /* memoria livre do processo do jogo (medida 1 vez, na 1a chamada) */
  uint64_t dm_pool, dm_free, dm_free_at, flex_free; int32_t rc_dm, rc_flex;
  struct taa_lut lut[TAA_NLUT];
  struct taa_rec rec[TAA_NREC];
};
_Static_assert(MH_TAA_DATA + sizeof(struct taa_area) <= 0x100000ULL, "taa area too big");
