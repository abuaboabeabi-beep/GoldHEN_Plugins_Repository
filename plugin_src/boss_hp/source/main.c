// Vida de chefe do Hollow Knight (CUSA13285) - plugin GoldHEN. NAO TESTADO no console.
#include <stdint.h>
#include <string.h>
#include <stdio.h>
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

static struct { void *quem; int max, ultimo; void *tipo; uint64_t quando; } lista[32];
static int prox = 0;

// chefe mostrado na barra
static void *chefe = 0;
static int chefeVida = 0, chefeMax = 1;
static uint64_t ultimoGolpe = 0;

HOOK_INIT(TakeDamage);
void (*TakeDamage)(void *self, void *metodo, Hit hit);

void TakeDamage_hook(void *self, void *metodo, Hit hit) {
    int antes = *(int *)((char *)self + OFF_HP);
    HOOK_CONTINUE(TakeDamage, void (*)(void *, void *, Hit), self, metodo, hit);
    int depois = *(int *)((char *)self + OFF_HP);

    if (depois >= antes) return;  // golpe nao tirou vida

    int i;
    for (i = 0; i < 32; i++)
        if (lista[i].quem == self && lista[i].tipo == *(void **)self) break;

    if (i == 32 || antes > lista[i].ultimo) {  // inimigo novo ou luta reiniciada
        if (i == 32) { i = prox; prox = (prox + 1) % 32; }
        lista[i].quem = self;
        lista[i].max = antes;
        lista[i].tipo = *(void **)self;
            }
    lista[i].ultimo = depois > 0 ? depois : 0;
    lista[i].quando = sceKernelGetProcessTime();
    if (lista[i].max < VIDA_MINIMA) return;  // inimigo comum: so a barrinha

    chefe = self;
    chefeVida = depois > 0 ? depois : 0;
    chefeMax = lista[i].max;
    ultimoGolpe = sceKernelGetProcessTime();
}

// barra de vida do chefe, embaixo da tela
typedef struct { float x, y, w, h; } Retangulo;
typedef struct { float r, g, b, a; } Cor;
static Cor  (*pegarCor)(void *, void *);
static void (*mudarCor)(void *, Cor, void *);
static int   (*largura)(void *);
static int   (*altura)(void *);
static void *(*branco)(void *);
static void  (*desenhar)(void *, Retangulo, void *, void *);

// barrinhas em cima dos inimigos comuns
typedef struct { float x, y, z; } Ponto;
static void *(*cameraPrincipal)(void *, void *);
static Ponto (*paraTela)(void *, Ponto, void *);
static void *(*transformDe)(void *, void *);
static Ponto (*posicaoDe)(void *, void *);

static void retangulo(Retangulo r, Cor c) {
    mudarCor(0, c, 0);
    desenhar(0, r, branco(0), 0);
}

// numeros "de relogio digital": "vida/total" centrado na barra
static void numeros(Retangulo barra, int vida, int total) {
    const uint8_t seg[10] = {0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F};
    char txt[24];
    int n = snprintf(txt, sizeof(txt), "%d/%d", vida, total);
    float a = barra.h * 0.8f, l = a * 0.5f, e = a * 0.14f, passo = l + e * 2;
    float x = barra.x + (barra.w - n * passo) / 2, y = barra.y + (barra.h - a) / 2;
    Cor branca = { 1, 1, 1, 1 };
    for (int i = 0; i < n; i++, x += passo) {
        if (txt[i] == '/') {
            for (int k = 0; k < 5; k++)
                retangulo((Retangulo){ x + (l - e) * k / 4, y + (a - e) * (4 - k) / 4, e, e * 1.6f }, branca);
            continue;
        }
        uint8_t s = seg[txt[i] - '0'];
        Retangulo r[7] = {
            { x, y, l, e },                        // cima
            { x + l - e, y, e, a / 2 },            // direita cima
            { x + l - e, y + a / 2, e, a / 2 },    // direita baixo
            { x, y + a - e, l, e },                // baixo
            { x, y + a / 2, e, a / 2 },            // esquerda baixo
            { x, y, e, a / 2 },                    // esquerda cima
            { x, y + (a - e) / 2, l, e },          // meio
        };
        for (int k = 0; k < 7; k++)
            if (s & (1 << k)) retangulo(r[k], branca);
    }
}

static void barrinhas(void) {
    void *camera = cameraPrincipal(0, 0);
    if (!camera) return;
    float w = (float)largura(0), h = (float)altura(0);
    uint64_t agora = sceKernelGetProcessTime();
    Cor antiga = pegarCor(0, 0);
    Cor escuro = { 0.1f, 0.1f, 0.1f, 0.8f }, vermelho = { 0.8f, 0.1f, 0.1f, 1.0f };

    for (int i = 0; i < 32; i++) {
        void *e = lista[i].quem;
        if (!e || lista[i].max >= VIDA_MINIMA) continue;
        // esquece: morto, parado ha 4 s, ou objeto que o jogo ja destruiu
        if (lista[i].ultimo <= 0 || agora - lista[i].quando > 4000000 ||
            *(void **)e != lista[i].tipo || *(void **)((char *)e + 0x10) == 0) {
            lista[i].quem = 0;
            continue;
        }
        void *t = transformDe(e, 0);
        if (!t) continue;
        Ponto p = paraTela(camera, posicaoDe(t, 0), 0);
        if (p.z < 0) continue;

        Retangulo fundo = { p.x - w * 0.03f, h - p.y - h * 0.09f, w * 0.06f, h * 0.018f };
        retangulo(fundo, escuro);
        Retangulo cheio = fundo;
        cheio.w = fundo.w * lista[i].ultimo / lista[i].max;
        retangulo(cheio, vermelho);
        numeros(fundo, lista[i].ultimo, lista[i].max);
    }
    mudarCor(0, antiga, 0);
}

HOOK_INIT(AoDesenhar);
void (*AoDesenhar)(void *self, void *metodo);

void AoDesenhar_hook(void *self, void *metodo) {
    HOOK_CONTINUE(AoDesenhar, void (*)(void *, void *), self, metodo);
    barrinhas();
    if (!chefe) return;
    // some quando o chefe morre ou depois de 10 s sem golpe
    uint64_t parado = sceKernelGetProcessTime() - ultimoGolpe;
    if (parado > 10000000 || (chefeVida == 0 && parado > 1000000)) { chefe = 0; return; }

    float w = (float)largura(0), h = (float)altura(0);
    Retangulo fundo = { w * 0.25f, h * 0.92f, w * 0.5f, h * 0.03f };
    Retangulo vida = fundo;
    vida.w = fundo.w * chefeVida / chefeMax;

    Cor antiga = pegarCor(0, 0);
    Cor escuro = { 0.1f, 0.1f, 0.1f, 0.8f }, vermelho = { 0.8f, 0.1f, 0.1f, 1.0f };
    mudarCor(0, escuro, 0);
    desenhar(0, fundo, branco(0), 0);
    mudarCor(0, vermelho, 0);
    desenhar(0, vida, branco(0), 0);
    numeros(fundo, chefeVida, chefeMax);
    mudarCor(0, antiga, 0);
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

            uint8_t *base = f - OFF_TAKEDAMAGE;
            largura  = (void *)(base + 0xDB4DE0);  // Screen.get_width
            altura   = (void *)(base + 0xDB4E30);  // Screen.get_height
            branco   = (void *)(base + 0xDBAAC0);  // Texture2D.get_whiteTexture
            desenhar = (void *)(base + 0xC98860);  // GUI.DrawTexture
            AoDesenhar = (void *)(base + 0x2F4410); // InputHandler.OnGUI
            pegarCor = (void *)(base + 0xC96B60);  // GUI.get_color
            mudarCor = (void *)(base + 0xC96C70);  // GUI.set_color
            cameraPrincipal = (void *)(base + 0x8CB060);  // Camera.get_main
            paraTela    = (void *)(base + 0x8CA9E0);  // Camera.WorldToScreenPoint
            transformDe = (void *)(base + 0x8CCDC0);  // Component.get_transform
            posicaoDe   = (void *)(base + 0xDBC050);  // Transform.get_position
            HOOK(AoDesenhar);
            Notify(TEX_ICON_SYSTEM, "boss_hp ativo (barra v4)");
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
    if (AoDesenhar) UNHOOK(AoDesenhar);
    return 0;
}

s32 attr_module_hidden module_start(s64 argc, const void *args) { return 0; }
s32 attr_module_hidden module_stop(s64 argc, const void *args) { return 0; }
