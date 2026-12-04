/* LPZ Framegen - notificacao na tela, igual para launcher, boot3 e frame gen (0043).
 * O toast em JSON (sceNotificationSend, InteractiveToastTemplateB) nao aparece em alguns firmwares (visto no 10.20: o
 * codigo chegava na chamada e nada surgia na tela). Agora:
 *   - manda o toast JSON e guarda o rc;
 *   - se o rc deu erro, ou o firmware e anterior ao 11.00, manda tambem pelo pedido simples do kernel
 *     (sceKernelSendNotificationRequest, o mesmo dos exemplos do ps5-payload-sdk, que funciona em todos os firmwares);
 *   - escreve no LPZ_LOG.txt a mensagem e os dois rc, para saber qual caminho funciona em cada console.
 * Precisa de <ps5/kernel.h>, <stdio.h>, <string.h>, <stdbool.h> antes. */
#pragma once
int sceNotificationSend(int userId, bool isLogged, const char *payload);
typedef struct { char useless1[45]; char message[3075]; } lpz_notify_req_t;
int sceKernelSendNotificationRequest(int, lpz_notify_req_t *, size_t, int);
#ifndef LPZ_NOTIFY_KERNEL_BELOW
#define LPZ_NOTIFY_KERNEL_BELOW 0x11000000u   /* firmwares abaixo do 11.00 recebem tambem o pedido do kernel */
#endif
static void lpz_notify(const char *msg) {
  /* o JSON quebra com aspas ou barras na mensagem: troca por apostrofo */
  char safe[300]; size_t n = 0;
  for (const char *p = msg; *p && n < sizeof safe - 1; p++) safe[n++] = (*p == '"' || *p == '\\') ? '\'' : *p;
  safe[n] = 0;
  char buf[640];
  snprintf(buf, sizeof buf, "{\"rawData\":{\"viewTemplateType\":\"InteractiveToastTemplateB\",\"channelType\":\"Downloads\",\"useCaseId\":\"IDC\",\"toastOverwriteType\":\"No\",\"isImmediate\":true,\"priority\":100,\"viewData\":{\"message\":{\"body\":\"%s\"}},\"platformViews\":{}},\"createdDateTime\":\"2026-01-01T00:00:00.000Z\",\"expirationDuration\":0,\"queueType\":\"NotificationQueue\",\"viewTemplateType\":\"InteractiveToastTemplateB\",\"localNotificationId\":\"lpzfg\"}", safe);
  int rc_json = sceNotificationSend(0xFE, true, buf);
  uint32_t fw = kernel_get_fw_version();
  int rc_kern = 1;   /* 1 = nao mandado */
  if (rc_json != 0 || fw < LPZ_NOTIFY_KERNEL_BELOW) {
    static lpz_notify_req_t req; memset(&req, 0, sizeof req);
    strncpy(req.message, msg, sizeof req.message - 1);
    rc_kern = sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
  }
  FILE *l = fopen("/data/lpz/LPZ_LOG.txt", "a");
  if (l) { char k[16]; if (rc_kern == 1) snprintf(k, sizeof k, "-"); else snprintf(k, sizeof k, "%#x", (unsigned)rc_kern);
           fprintf(l, "notificacao: \"%s\" json rc=%#x kernel rc=%s (fw %x.%02x)\n", msg, (unsigned)rc_json, k,
                   (fw >> 24) & 0xff, (fw >> 16) & 0xff); fclose(l); }
}
