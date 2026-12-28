// Vida de chefe do Hollow Knight (CUSA13285) - plugin GoldHEN. NAO TESTADO no console.
#include <stdint.h>
#include <string.h>
#include <orbis/libkernel.h>
#include <Common.h>
#include "plugin_common.h"

attr_public const char *g_pluginName = "boss_hp";
attr_public const char *g_pluginDesc = "Vida dos chefes a cada 10%";
attr_public const char *g_pluginAuth = "boss_hp";
attr_public uint32_t g_pluginVersion = 0x00000100;

#define OFF_TAKEDAMAGE 0xD8950   // HealthManager.TakeDamage
#define OFF_HP         0xE8      // campo hp do HealthManager
#define VIDA_MINIMA    200       // abaixo disso nao avisa

// HitInstance vai pela pilha; o tamanho com folga so copia bytes a mais
typedef struct { uint64_t dados[16]; } Hit;

static struct { void *quem; int max, ultimo, faixa; } lista[32];
static int prox = 0;

HOOK_INIT(TakeDamage);
void (*TakeDamage)(void *self, void *metodo, Hit hit);

void TakeDamage_hook(void *self, void *metodo, Hit hit) {
    int antes = *(int *)((char *)self + OFF_HP);
    HOOK_CONTINUE(TakeDamage, void (*)(void *, void *, Hit), self, metodo, hit);
    int depois = *(int *)((char *)self + OFF_HP);

    if (depois >= antes) return;  // golpe nao tirou vida

    int i;
    for (i = 0; i < 32; i++)
        if (lista[i].quem == self) break;

    if (i == 32 || antes > lista[i].ultimo) {  // inimigo novo ou luta reiniciada
        if (antes < VIDA_MINIMA) return;
        if (i == 32) { i = prox; prox = (prox + 1) % 32; }
        lista[i].quem = self;
        lista[i].max = antes;
        lista[i].faixa = 10;
    }
    lista[i].ultimo = depois;

    int vida = depois > 0 ? depois : 0;
    int faixa = (vida * 10 + lista[i].max - 1) / lista[i].max;
    if (faixa >= lista[i].faixa) return;
    lista[i].faixa = faixa;

    char barra[11];
    for (int k = 0; k < 10; k++) barra[k] = k < faixa ? '|' : '.';
    barra[10] = 0;
    Notify(TEX_ICON_SYSTEM, "Vida: %d/%d\n[%s] %d%%", vida, lista[i].max, barra, faixa * 10);
}

// espera o jogo carregar o modulo do codigo e so entao instala o gancho
static void *esperar(void *arg) {
    for (int t = 0; t < 120; t++) {
        OrbisKernelModule mods[256];
        size_t n = 0;
        sceKernelGetModuleList(mods, 256, &n);
        for (size_t i = 0; i < n; i++) {
            OrbisKernelModuleInfo info;
            memset(&info, 0, sizeof(info));
            info.size = sizeof(info);
            if (sceKernelGetModuleInfo(mods[i], &info) != 0) continue;
            if (!strstr(info.name, "Il2CppUserAssemblies")) continue;

            uint8_t *f = (uint8_t *)info.segmentInfo[0].address + OFF_TAKEDAMAGE;
            const uint8_t esperado[] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56};
            if (memcmp(f, esperado, sizeof(esperado)) != 0) {
                Notify(TEX_ICON_SYSTEM, "boss_hp: versao do jogo diferente");
                return NULL;
            }
            TakeDamage = (void *)f;
            HOOK(TakeDamage);
            Notify(TEX_ICON_SYSTEM, "boss_hp ativo");
            return NULL;
        }
        sceKernelSleep(1);
    }
    Notify(TEX_ICON_SYSTEM, "boss_hp: codigo do jogo nao encontrado");
    return NULL;
}

s32 attr_public plugin_load(s32 argc, const char *argv[]) {
    OrbisPthread th;
    scePthreadCreate(&th, NULL, esperar, NULL, "boss_hp");
    return 0;
}

s32 attr_public plugin_unload(s32 argc, const char *argv[]) {
    if (TakeDamage) UNHOOK(TakeDamage);
    return 0;
}

s32 attr_module_hidden module_start(s64 argc, const void *args) { return 0; }
s32 attr_module_hidden module_stop(s64 argc, const void *args) { return 0; }
