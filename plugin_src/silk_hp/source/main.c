// Vida de chefe do Silksong - plugin GoldHEN. NAO TESTADO no console.
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <orbis/libkernel.h>
#include <Common.h>
#include "plugin_common.h"

attr_public const char *g_pluginName = "silk_hp";
attr_public const char *g_pluginDesc = "Vida dos chefes a cada 10%";
attr_public const char *g_pluginAuth = "silk_hp";
attr_public uint32_t g_pluginVersion = 0x00000100;

#define OFF_TAKEDAMAGE 0x1A5EF00   // HealthManager.TakeDamage
#define OFF_HP         0xA8      // campo hp do HealthManager
#define VIDA_MINIMA    200       // abaixo disso nao avisa

// HitInstance vai pela pilha; o tamanho com folga so copia bytes a mais
typedef struct { uint64_t dados[64]; } Hit;

static struct { void *quem; int max, ultimo; void *tipo; uint64_t quando; } lista[32];
static int prox = 0;

// chefe mostrado na barra
static void *chefe = 0;
static int chefeVida = 0, chefeMax = 1;
static char chefeNome[48];
static char *(*pegarNome)(void *, void *);
static uint64_t ultimoGolpe = 0;

static void nomeDoChefe(void *obj, char *saida);

static void *dono = 0;  // gancho que esta desenhando
static void *(*criarGUI)(void *);  // PlayMakerGUI.get_Instance: cria o objeto que desenha

HOOK_INIT(TakeDamage);
void (*TakeDamage)(void *self, void *metodo, Hit hit);

void TakeDamage_hook(void *self, void *metodo, Hit hit) {
    int antes = *(int *)((char *)self + OFF_HP);
    HOOK_CONTINUE(TakeDamage, void (*)(void *, void *, Hit), self, metodo, hit);
    int depois = *(int *)((char *)self + OFF_HP);

    static int tentou = 0;
    if (!dono && !tentou && criarGUI) { tentou = 1; criarGUI(0); }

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

    if (!dono) Notify(TEX_ICON_SYSTEM, "Vida: %d/%d", lista[i].ultimo, lista[i].max);
    chefe = self;
    nomeDoChefe(self, chefeNome);
    chefeVida = depois > 0 ? depois : 0;
    chefeMax = lista[i].max;
    ultimoGolpe = sceKernelGetProcessTime();
}

// barra de vida do chefe, embaixo da tela
typedef struct { float x, y, w, h; } Retangulo;
typedef struct { float r, g, b, a; } Cor;
static Cor  (*pegarCor)(void *);
static void (*mudarCor)(Cor, void *);
static int   (*largura)(void *);
static int   (*altura)(void *);
static void *(*branco)(void *);
static void  (*desenhar)(Retangulo, void *, void *);

// barrinhas em cima dos inimigos comuns
typedef struct { float x, y, z; } Ponto;
static void *(*cameraPrincipal)(void *);
static Ponto (*paraTela)(void *, Ponto, void *);
static void *(*transformDe)(void *, void *);
static Ponto (*posicaoDe)(void *, void *);

static void retangulo(Retangulo r, Cor c) {
    mudarCor(c, 0);
    desenhar(r, branco(0), 0);
}

static const uint8_t LARG[39] = {15,16,15,16,15,13,16,16,9,10,16,13,16,16,16,14,16,16,14,14,16,15,16,15,14,14,13,13,13,13,13,13,13,13,13,13,7,8,6};
static const uint16_t LETRA[39][14] = {
{0x1c0,0x1c0,0x3e0,0x3e0,0x3f0,0x7b0,0x790,0xf18,0xf08,0xffc,0x1e0c,0x1e04,0x3e06,0x7f0f},
{0xffe,0x3e7c,0x3c38,0x3c38,0x3c38,0x1f78,0xff8,0x3c38,0x7838,0x7838,0x7838,0x7c38,0x3e7c,0x1ffe},
{0x1ff0,0x3878,0x303c,0x301e,0x1e,0x1e,0x1e,0x1e,0x1e,0x1e,0x301e,0x303c,0x1878,0xff0},
{0x7fe,0x1e3c,0x3c3c,0x383c,0x783c,0x783c,0x783c,0x783c,0x783c,0x783c,0x383c,0x3c3c,0x1e3c,0x7fe},
{0x3ffe,0x307c,0x3078,0x78,0xc78,0xc78,0xff8,0xc78,0xc78,0x78,0x78,0x3078,0x307c,0x3ffe},
{0x1ffe,0x183c,0x1038,0x3c,0x63c,0x63c,0x7fc,0x63c,0x63c,0x3c,0x3c,0x38,0x3c,0xfe},
{0x1ff0,0x3878,0x303c,0x301e,0x201e,0x1e,0x1e,0x3c1e,0x7c1e,0x781e,0x781e,0x783c,0x3878,0x1ff0},
{0xfe7e,0x3c3c,0x3c3c,0x3c3c,0x3c3c,0x3c3c,0x3ffc,0x3c3c,0x3c3c,0x3c3c,0x3c3c,0x3c3c,0x3c3c,0xfe7e},
{0xfe,0x7c,0x38,0x38,0x38,0x38,0x38,0x38,0x38,0x38,0x38,0x38,0x7c,0xfe},
{0x3fc,0xf0,0xf0,0xf0,0xf0,0xf0,0xf0,0xf0,0xf0,0xf0,0xf0,0xf0,0xf0,0xf0},
{0x7cfe,0x1c3c,0xc3c,0x63c,0x33c,0x1bc,0x1fc,0x3fc,0x7bc,0xf3c,0x1f3c,0x3e3c,0x7c3c,0xf8fe},
{0xfe,0x3c,0x38,0x3c,0x3c,0x3c,0x3c,0x3c,0x3c,0x3c,0x3c,0x1838,0x183c,0x1ffe},
{0x781f,0x3c3c,0x3c3c,0x3c3c,0x3e74,0x3a74,0x3a74,0x3b64,0x39e4,0x39e4,0x39c4,0x38c4,0x3804,0x7c0f},
{0x781e,0x303c,0x307c,0x30fc,0x30fc,0x31ec,0x33ec,0x37cc,0x378c,0x3f0c,0x3e0c,0x3e0c,0x3c0c,0x381e},
{0xff0,0x1c38,0x3c3c,0x781e,0x781e,0x781e,0x781e,0x781e,0x781e,0x781e,0x781e,0x3c3c,0x1c38,0xff0},
{0x7fe,0x1f3c,0x1e38,0x3c38,0x3c38,0x1e38,0x1f38,0xff8,0x38,0x38,0x38,0x38,0x3c,0xfe},
{0xff0,0x1c38,0x3c3c,0x781e,0x781e,0x781e,0x781e,0x781e,0x781e,0x781e,0x781e,0x3c3c,0x1c38,0xff0},
{0xffe,0x1e7c,0x3c38,0x3c38,0x3c38,0x1c38,0xff8,0x7f8,0xf38,0x1e38,0x1e38,0x3c38,0x7c7c,0xf8fe},
{0xff8,0xe1c,0xc0e,0x80e,0x3e,0x1fe,0x7fc,0xff8,0x1fe0,0x1e00,0x1c06,0x1c06,0xe1e,0x7fc},
{0x3fff,0x31e3,0x31e3,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x7f8},
{0xf8ff,0x303c,0x303c,0x303c,0x303c,0x303c,0x303c,0x303c,0x303c,0x303c,0x303c,0x1078,0x1cf8,0xff0},
{0x787f,0x303e,0x103c,0x183c,0x1878,0x878,0xc78,0x4f0,0x6f0,0x7e0,0x3e0,0x3e0,0x1c0,0x1c0},
{0xe31f,0x438e,0x438e,0x678e,0x279c,0x27dc,0x265c,0x3e5c,0x1e78,0x1e78,0x1e78,0x1c38,0xc30,0xc30},
{0x3e7f,0xc3e,0xc3c,0x678,0x3f0,0x3f0,0x1e0,0x3e0,0x7e0,0x7b0,0xf10,0x1f18,0x3e0c,0x7f1f},
{0x3c7f,0x183e,0xc3c,0x478,0x678,0x2f0,0x3f0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x7f8},
{0x1ffe,0x1f06,0xf02,0xf80,0x7c0,0x3c0,0x3e0,0x1f0,0xf0,0x78,0x7c,0x103e,0x103e,0x1ffe},
{0x3f8,0x79c,0x71c,0xf1e,0xf1e,0xf1e,0xf1e,0xf1e,0xf1e,0xf1e,0xf1e,0x71c,0x79c,0x3f8},
{0x1f0,0x1f8,0x1ec,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x7fc},
{0x1fe,0x7ce,0x786,0x782,0x780,0x780,0x380,0x1c0,0xe0,0x70,0x418,0x65e,0x7fe,0x7fe},
{0x3fc,0x78e,0x786,0x780,0x780,0x3c0,0x1f0,0x7c0,0x780,0xf00,0xf02,0xf06,0x786,0x3fc},
{0x3c0,0x3e0,0x3e0,0x3f0,0x3d8,0x3d8,0x3cc,0x3c4,0x3c6,0xffe,0x3c0,0x3c0,0x3c0,0xff0},
{0x7fc,0x7fc,0x6c,0x4,0xe4,0x3fc,0x78c,0x780,0xf00,0xf00,0x700,0x786,0x78e,0x3fc},
{0x7f0,0x638,0x41c,0x1c,0x1e,0x3fe,0x73e,0xf1e,0xf1e,0xf1e,0xf1e,0xf1c,0x73c,0x3f8},
{0x7fe,0x7fe,0x7fe,0x606,0x300,0x300,0x180,0x180,0xc0,0xc0,0xc0,0x60,0x60,0x30},
{0x3f8,0x79c,0x71e,0xf1e,0x71c,0x7bc,0x3f8,0x7bc,0xf1e,0xf1e,0xf1e,0xf1e,0x71c,0x3f8},
{0x1f8,0x39c,0x71e,0x71e,0xf1e,0xf1e,0xf1e,0xf9c,0xff8,0xf00,0x700,0x704,0x38c,0x1fc},
{0x60,0x30,0x30,0x30,0x38,0x18,0x18,0x1c,0xc,0xc,0xc,0x6,0x6,0x6},
{0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x7e,0x7e,0x0,0x0,0x0,0x0},
{0xc,0xc,0xc,0xc,0xc,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0,0x0},
};
static const char *ORDEM = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/-'";

// escreve centrado em cx; alt = altura da letra
static void escrever(const char *t, float cx, float y, float alt) {
    float p = alt / 14.0f, total = 0;
    for (const char *c = t; *c; c++) {
        const char *k = strchr(ORDEM, *c);
        total += p * (k ? LARG[k - ORDEM] + 2 : 6);
    }
    float x = cx - total / 2;
    Cor sombra = { 0, 0, 0, 0.9f }, branca = { 0.95f, 0.95f, 0.92f, 1 };
    for (const char *c = t; *c; c++) {
        const char *k = strchr(ORDEM, *c);
        if (!k) { x += p * 6; continue; }
        int g = k - ORDEM;
        for (int passada = 0; passada < 2; passada++) {
            float d = passada ? 0 : p * 1.2f;
            for (int l = 0; l < 14; l++)
                for (int a = 0; a < LARG[g]; a++) {
                    if (!(LETRA[g][l] >> a & 1)) continue;
                    int b = a;
                    while (b < LARG[g] && (LETRA[g][l] >> b & 1)) b++;
                    retangulo((Retangulo){ x + a * p + d, y + l * p + d, (b - a) * p, p * 1.1f }, passada ? branca : sombra);
                    a = b;
                }
        }
        x += p * (LARG[g] + 2);
    }
}

static void numeros(Retangulo barra, int vida, int total, float tam) {
    char txt[24];
    snprintf(txt, sizeof(txt), "%d/%d", vida, total);
    escrever(txt, barra.x + barra.w / 2, barra.y + barra.h * (1 - tam) / 2, barra.h * tam);
}

// moldura clara com losangos nas pontas
static void moldura(Retangulo r, float e) {
    Cor c = { 0.92f, 0.92f, 0.88f, 1 };
    retangulo((Retangulo){ r.x - e * 2, r.y - e * 2, r.w + e * 4, e }, c);
    retangulo((Retangulo){ r.x - e * 2, r.y + r.h + e, r.w + e * 4, e }, c);
    float meio = r.y + r.h / 2, raio = r.h / 2 + e * 3;
    for (int lado = 0; lado < 2; lado++) {
        float cx = lado ? r.x + r.w + raio * 0.6f : r.x - raio * 0.6f;
        for (int i = -6; i <= 6; i++) {
            float meia = raio * 0.6f * (1 - (i < 0 ? -i : i) / 7.0f);
            retangulo((Retangulo){ cx - meia, meio + i * raio / 6, meia * 2, raio / 6 + 1 }, c);
        }
    }
}

// nome interno do objeto -> nome do chefe
static void nomeDoChefe(void *obj, char *saida) {
    char cru[40] = {0};
    char *s = pegarNome(obj, 0);  // string do jogo: tamanho em 0x10, letras UTF-16 em 0x14
    if (s) {
        int n = *(int *)(s + 0x10);
        for (int i = 0; i < n && i < 39; i++) cru[i] = s[0x14 + i * 2];
    }
    int j = 0;  // desconhecido: mostra o nome interno em maiusculas
    for (int i = 0; cru[i] && cru[i] != '('; i++)
        saida[j++] = cru[i] >= 'a' && cru[i] <= 'z' ? cru[i] - 32 : cru[i];
    saida[j] = 0;
}

static void barrinhas(void) {
    void *camera = cameraPrincipal(0);
    if (!camera) return;
    float w = (float)largura(0), h = (float)altura(0);
    uint64_t agora = sceKernelGetProcessTime();
    Cor antiga = pegarCor(0);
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
        numeros(fundo, lista[i].ultimo, lista[i].max, 0.55f);
        moldura(fundo, h * 0.0015f);
    }
    mudarCor(antiga, 0);
}

static void pintar(void) {
    barrinhas();
    if (!chefe) return;
    // some quando o chefe morre ou depois de 10 s sem golpe
    uint64_t parado = sceKernelGetProcessTime() - ultimoGolpe;
    if (parado > 10000000 || (chefeVida == 0 && parado > 1000000)) { chefe = 0; return; }

    float w = (float)largura(0), h = (float)altura(0);
    Retangulo fundo = { w * 0.25f, h * 0.92f, w * 0.5f, h * 0.028f };
    Retangulo vida = fundo;
    vida.w = fundo.w * chefeVida / chefeMax;

    Cor antiga = pegarCor(0);
    Cor escuro = { 0.1f, 0.1f, 0.1f, 0.8f }, vermelho = { 0.8f, 0.1f, 0.1f, 1.0f };
    mudarCor(escuro, 0);
    desenhar(fundo, branco(0), 0);
    mudarCor(vermelho, 0);
    desenhar(vida, branco(0), 0);
    numeros(fundo, chefeVida, chefeMax, 0.76f);
    moldura(fundo, h * 0.003f);
    escrever(chefeNome, w * 0.5f, fundo.y - h * 0.045f, h * 0.03f);
    mudarCor(antiga, 0);
}

HOOK_INIT(Gancho1);
void (*Gancho1)(void *self, void *metodo);
void Gancho1_hook(void *self, void *metodo) {
    HOOK_CONTINUE(Gancho1, void (*)(void *, void *), self, metodo);
    if (!dono) { dono = (void *)Gancho1; Notify(TEX_ICON_SYSTEM, "silk_hp: desenho 1"); }
    if (dono == (void *)Gancho1) pintar();
}

HOOK_INIT(Gancho2);
void (*Gancho2)(void *self, void *metodo);
void Gancho2_hook(void *self, void *metodo) {
    HOOK_CONTINUE(Gancho2, void (*)(void *, void *), self, metodo);
    if (!dono) { dono = (void *)Gancho2; Notify(TEX_ICON_SYSTEM, "silk_hp: desenho 2"); }
    if (dono == (void *)Gancho2) pintar();
}

HOOK_INIT(Gancho3);
void (*Gancho3)(void *self, void *metodo);
void Gancho3_hook(void *self, void *metodo) {
    HOOK_CONTINUE(Gancho3, void (*)(void *, void *), self, metodo);
    if (!dono) { dono = (void *)Gancho3; Notify(TEX_ICON_SYSTEM, "silk_hp: desenho 3"); }
    if (dono == (void *)Gancho3) pintar();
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
            if (!strstr(info.name, "UserAssemblies")) continue;

            uint8_t *f = (uint8_t *)info.segmentInfo[0].address + OFF_TAKEDAMAGE;
            const uint8_t esperado[] = {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56};
            if (memcmp(f, esperado, sizeof(esperado)) != 0) {
                Notify(TEX_ICON_SYSTEM, "silk_hp: versao do jogo diferente");
                return NULL;
            }
            TakeDamage = (void *)f;
            HOOK(TakeDamage);

            uint8_t *base = f - OFF_TAKEDAMAGE;
            largura  = (void *)(base + 0x4385BB0);  // Screen.get_width
            altura   = (void *)(base + 0x4385BE0);  // Screen.get_height
            branco   = (void *)(base + 0x43B83D0);  // Texture2D.get_whiteTexture
            desenhar = (void *)(base + 0x442B280);  // GUI.DrawTexture
            Gancho1 = (void *)(base + 0x3BAEB20);  // PlayMakerGUI.OnGUI
            Gancho2 = (void *)(base + 0x1D31950);  // GUIDrawer.OnGUI
            Gancho3 = (void *)(base + 0x1AA79D0);  // VibrationHudDrawer.OnGUI
            pegarCor = (void *)(base + 0x4428EF0);  // GUI.get_color
            mudarCor = (void *)(base + 0x4428FE0);  // GUI.set_color
            cameraPrincipal = (void *)(base + 0x4374940);  // Camera.get_main
            paraTela    = (void *)(base + 0x4373660);  // Camera.WorldToScreenPoint
            transformDe = (void *)(base + 0x43DB550);  // Component.get_transform
            posicaoDe   = (void *)(base + 0x43F30F0);  // Transform.get_position
            pegarNome = (void *)(base + 0x43E9070);  // Object.get_name
            criarGUI = (void *)(base + 0x3BAD2F0);
            HOOK(Gancho1);
            HOOK(Gancho2);
            HOOK(Gancho3);
            Notify(TEX_ICON_SYSTEM, "silk_hp ativo (v3)");
            return NULL;
        }
        sceKernelSleep(1);
    }
    Notify(TEX_ICON_SYSTEM, "silk_hp: codigo do jogo nao encontrado");
    return NULL;
}

s32 attr_public plugin_load(s32 argc, const char *argv[]) {
    OrbisPthread th;
    scePthreadCreate(&th, NULL, esperar, NULL, "silk_hp");
    return 0;
}

s32 attr_public plugin_unload(s32 argc, const char *argv[]) {
    if (TakeDamage) UNHOOK(TakeDamage);
    if (Gancho1) { UNHOOK(Gancho1); UNHOOK(Gancho2); UNHOOK(Gancho3); }
    return 0;
}

s32 attr_module_hidden module_start(s64 argc, const void *args) { return 0; }
s32 attr_module_hidden module_stop(s64 argc, const void *args) { return 0; }
