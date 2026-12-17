#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <time.h>

MYMODCFG(net.fpsmod.teste, FPS Teste, 85.0, VoceMesmo)

// v43: com a camera perto (1a pessoa), esconde cabeca e tronco em moto/bicicleta/
// quadri e so a cabeca nos outros veiculos, a pe e nadando
// e a camera esta perto da cabeca (primeira pessoa). Nao altera arquivos.
static void Note(const char* msg)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/fpsteste.txt", aml->GetAndroidDataPath());
    FILE* f = fopen(path, "a");
    if (f) { fprintf(f, "%s\n", msg); fclose(f); }
}

typedef void* (*FindPlayerPed_t)(int);
typedef void* (*FindPlayerVehicle_t)(int, bool);
typedef void* (*GetHier_t)(void*);
typedef int   (*GetIndex_t)(void*, int);
typedef void  (*Render_t)(void*);

static FindPlayerPed_t     FindPlayerPed;
static FindPlayerVehicle_t FindPlayerVehicle;
static GetHier_t           GetHier;
static GetIndex_t          GetIndex;
static Render_t            Render_orig;
static char*               Camera;

// ---- ajuste da camera por veiculo (arquivo fpsajustes.txt) ----
struct Vec3 { float x, y, z; };
struct Ajuste { int modelo; float frente, altura, inclina; };
static Ajuste gAjustes[300];
static int gNumAjustes = 0;
static float gInclinar = 1.0f;      // linha "inclinar N" (0 desliga, 1 total)
static float gOlhar = 1.0f;         // linha "olhar N": 0 desliga, negativo inverte
static float gBaixo = 2.0f;         // linha "baixo N": a pe, olhando mais que isso
                                    // para baixo a cabeca nao e escondida

// a pe: quanto a camera fica a frente do corpo (metros): base, extra se gordo,
// extra se musculoso. Linha "ape B G M" no fpsajustes.txt
static float gApe[3] = { 0.05f, 0.06f, 0.02f };

static const char* PADRAO = R"TXT(# FIRST PERSON CAMERA SETTINGS (file name must be: fpsajustes.txt)
#
# One vehicle per line:   number  forward  height  tilt
#   forward: meters (positive = camera forward, negative = backward)
#   height:  meters (positive = higher, negative = lower)
#   tilt:    degrees (positive = look down, negative = look up)
# Limits: forward and height -1.00 to 1.00, tilt -45 to 45.
# Save the file and go back to the game: changes apply within 2 seconds.
# Lines starting with # are ignored. Only the first line of each number counts.

# ===== GENERAL =====
# On foot, how far the camera sits ahead of the body (meters): base, extra if fat, extra if muscular
ape 0.05 0.06 0.02
# On foot, keep the head hidden when looking down (2 = always hidden)
baixo 2
# Helicopters and planes roll the view (0 = off, 1.0 = full)
inclinar 1.0
# Drag your finger to look around inside vehicles (1.0 = normal speed, 0 = off, -1.0 = inverted)
olhar 1.0

# ===== CARS AND TRUCKS =====
445   0.00   0.00  0     # Admiral
602   0.00   0.00  0     # Alpha
416  -0.05   0.10  0     # Ambulance
485   0.00   0.00  0     # Baggage
568   0.00   0.00  0     # Bandito
429   0.00   0.00  0     # Banshee
433   0.00   0.00  0     # Barracks
499   0.00   0.00  0     # Benson
459   0.00   0.00  0     # Berkley's RC Van
424   0.00   0.00  0     # BF Injection
536   0.00   0.00  0     # Blade
496   0.00   0.00  0     # Blista Compact
504   0.00   0.00  0     # Bloodring Banger
422   0.00   0.00  0     # Bobcat
498   0.00   0.00  0     # Boxville
609   0.00   0.00  0     # Boxville Mission
401   0.00   0.00  0     # Bravura
575   0.00   0.10  2     # Broadway
518   0.00   0.00  0     # Buccaneer
402   0.00   0.00  0     # Buffalo
541   0.00   0.00  0     # Bullet
482   0.00   0.00  0     # Burrito
431  -0.08   0.20  2     # Bus
438   0.00   0.10  0     # Cabbie
457   0.00   0.00  0     # Caddy
527   0.00   0.00  0     # Cadrona
483   0.00   0.00  0     # Camper
524   0.00   0.00  0     # Cement Truck
415   0.00   0.00  0     # Cheetah
542   0.00   0.00  0     # Clover
589   0.00   0.00  0     # Club
437   0.00   0.00  0     # Coach
532   0.00   0.00  0     # Combine Harvester
480   0.00   0.00  0     # Comet
578   0.00   0.00  0     # DFT-30
486   0.00   0.00  0     # Dozer
406   0.00   0.00  0     # Dumper
573   0.00   0.00  0     # Dune
507  -0.15   0.15  0     # Elegant
562   0.00   0.00  0     # Elegy
585   0.00   0.00  0     # Emperor
427   0.00   0.00  0     # Enforcer
419   0.00   0.00  0     # Esperanto
587   0.00   0.00  0     # Euros
490  -0.10   0.10  0     # FBI Rancher
528   0.05   0.09  0     # FBI Truck
533   0.00   0.00  0     # Feltzer
407  -0.30  -0.12  0     # Fire Truck
544   0.00  -0.08  0     # Fire Truck Ladder
565   0.00   0.00  0     # Flash
455   0.00   0.00  0     # Flatbed
530   0.00   0.00  0     # Forklift
526   0.00   0.00  0     # Fortune
466   0.00   0.00  0     # Glendale
604   0.00   0.00  0     # Glendale Damaged
492   0.00   0.00  0     # Greenwood
474   0.00   0.09  2     # Hermes
588   0.00   0.00  0     # Hotdog
434   0.00   0.10  2     # Hotknife
494   0.00   0.15  0     # Hotring Racer
503   0.00   0.15  0     # Hotring Racer 2
502   0.00   0.15  0     # Hotring Racer 3
579   0.00   0.00  0     # Huntley
545   0.00   0.06  2     # Hustler
411   0.00   0.00  0     # Infernus
546   0.00   0.00  0     # Intruder
559   0.00   0.00  0     # Jester
508   0.00   0.00  0     # Journey
571  -0.50   0.00  0     # Kart
400   0.00   0.00  0     # Landstalker
403   0.00   0.00  0     # Linerunner
517   0.00   0.00  0     # Majestic
410   0.00   0.00  0     # Manana
551   0.00   0.00  0     # Merit
500   0.00   0.00  0     # Mesa
444  -0.15   0.15  0     # Monster
556  -0.15   0.15  0     # Monster 2
557  -0.15   0.15  0     # Monster 3
418   0.00   0.00  0     # Moonbeam
572  -0.07  -0.02  2     # Mower
423   0.00   0.00  0     # Mr. Whoopee
414   0.00   0.00  0     # Mule
516   0.00   0.00  0     # Nebula
582   0.00   0.00  0     # Newsvan
467   0.00   0.00  0     # Oceanic
443   0.00   0.00  0     # Packer
470   0.00   0.00  0     # Patriot
404   0.00   0.00  0     # Perennial
603   0.00   0.00  0     # Phoenix
600   0.00   0.00  0     # Picador
596   0.00   0.00  0     # Police LS
598   0.00   0.00  0     # Police LV
599   0.00   0.00  0     # Police Ranger
597   0.00   0.00  0     # Police SF
413   0.00   0.00  0     # Pony
426   0.00   0.00  0     # Premier
436   0.00   0.00  0     # Previon
547   0.00   0.00  0     # Primo
489   0.00   0.00  0     # Rancher
505   0.00   0.00  0     # Rancher Lure
479   0.00   0.00  0     # Regina
534   0.00   0.00  0     # Remington
432   0.00   0.00  0     # Rhino
515   0.00   0.00  0     # Roadtrain
442   0.00   0.00  0     # Romero
440   0.00   0.00  0     # Rumpo
601   1.00   0.00  0     # S.W.A.T.
475   0.00   0.00  0     # Sabre
543   0.00   0.00  0     # Sadler
605   0.00   0.00  0     # Sadler Damaged
495  -0.17   0.10  0     # Sandking
567   0.00   0.00  0     # Savanna
428   0.00   0.00  0     # Securicar
405   0.00   0.00  0     # Sentinel
535   0.00   0.00  0     # Slamvan
458   0.00   0.00  0     # Solair
580   0.00   0.00  0     # Stafford
439   0.00   0.00  0     # Stallion
561   0.00   0.00  0     # Stratum
409   0.00   0.00  0     # Stretch
560   0.00   0.00  0     # Sultan
550   0.00   0.00  0     # Sunrise
506   0.00   0.00  0     # Super GT
574   0.00   0.00  0     # Sweeper
566   0.00   0.00  0     # Tahoma
549   0.00   0.00  0     # Tampa
514   0.00   0.09  2     # Tanker
420   0.00   0.00  0     # Taxi
576   0.00   0.00  0     # Tornado
525   0.00   0.00  0     # Towtruck
531   0.00   0.00  0     # Tractor
408   0.00   0.00  0     # Trashmaster
583   0.00   0.00  0     # Tug
451   0.00   0.00  0     # Turismo
558   0.00   0.00  0     # Uranus
552   0.00   0.00  0     # Utility Van
540   0.00   0.00  0     # Vincent
491   0.00   0.00  0     # Virgo
412   0.00   0.00  0     # Voodoo
478   0.00   0.00  0     # Walton
421   0.00   0.00  0     # Washington
529   0.00   0.00  0     # Willard
555   0.00   0.00  0     # Windsor
456   0.00   0.00  0     # Yankee
554   0.00   0.00  0     # Yosemite
477   0.00   0.00  0     # ZR-350

# ===== MOTORCYCLES AND QUAD =====
581   0.00   0.00  0     # BF-400
462   0.00   0.00  0     # Faggio
521   0.00   0.00  0     # FCR-900
463   0.10   0.13  -2    # Freeway
523   0.00   0.00  0     # HPV1000
522   0.00   0.00  0     # NRG-500
461   0.00   0.00  0     # PCJ-600
448   0.00   0.00  0     # Pizzaboy
471   0.00   0.00  0     # Quadbike
468   0.10   0.00  0     # Sanchez
586   0.00   0.00  0     # Wayfarer

# ===== BICYCLES =====
509   0.00  -0.05  8     # Bike
481  -0.10  -0.20  -8    # BMX
510  -0.20  -0.05  4     # Mountain Bike

# ===== BOATS =====
472   0.17  -0.27  3     # Coastguard
473   0.20  -0.27  3     # Dinghy
493  -0.40   0.40  6     # Jetmax
595  -0.20   0.15  4     # Launch
484   0.10  -0.20  5     # Marquis
430  -0.10   0.08  6     # Predator
453  -0.10  -0.10  -2    # Reefer
452  -0.25   0.15  2     # Speeder
446  -0.30   0.28  5     # Squalo
454  -0.35   0.35  5     # Tropic
539  -0.20   0.00  0     # Vortex

# ===== HELICOPTERS =====
548  -0.10   0.20  3     # Cargobob
425  -0.20   0.10  3     # Hunter
417  -0.30   0.25  6     # Leviathan
487  -0.20   0.10  3     # Maverick
488   0.00   0.00  0     # News Chopper
497  -0.20   0.10  3     # Police Maverick
563  -0.30   0.35  3     # Raindance
447  -0.20   0.10  6     # Seasparrow
469   0.00   0.00  0     # Sparrow

# ===== PLANES =====
592   0.00   0.00  0     # Andromada
577   0.00   0.00  0     # AT-400
511   0.00   0.00  0     # Beagle
512  -0.13   0.16  6     # Cropduster
593   0.00   0.00  0     # Dodo
520  -0.20   0.00  0     # Hydra
553  -0.10   0.10  3     # Nevada
476  -0.20   0.20  5     # Rustler
519  -0.25   0.10  0     # Shamal
460   0.00   0.00  0     # Skimmer
513  -0.20   0.09  4     # Stuntplane

# ===== RC VEHICLES =====
441   0.00   0.00  0     # RC Bandit
464   0.00   0.00  0     # RC Baron
594   0.00   0.00  0     # RC Cam
501   0.00   0.00  0     # RC Goblin
465   0.00   0.00  0     # RC Raider
564   0.00   0.00  0     # RC Tiger

# ===== TRAINS =====
590   0.00   0.00  0     # Box Freight
537   0.00   0.00  0     # Freight
569   0.00   0.00  0     # Freight Train Flatbed
538   0.00   0.00  0     # Streak
570   0.00   0.00  0     # Streak Train Trailer
449   0.00   0.00  0     # Tram

# ===== TRAILERS =====
606   0.00   0.00  0     # Baggage Trailer (covered)
607   0.00   0.00  0     # Baggage Trailer (uncovered)
610   0.00   0.00  0     # Farm Trailer
611   0.00   0.00  0     # Street Clean Trailer
608   0.00   0.00  0     # Trailer (Stairs)
584   0.00   0.00  0     # Trailer (Tanker Commando)
435   0.00   0.00  0     # Trailer 1
450   0.00   0.00  0     # Trailer 2
591   0.00   0.00  0     # Trailer 3
)TXT";

static float Limite(float v, float m) { return v != v ? 0 : v > m ? m : v < -m ? -m : v; }

// v85: tiro tracante dos avioes e helicopteros armados (Hunter, Seasparrow, Rustler, Hydra, Predator).
// O traco do jogo e uma linha parada saindo do canhao: da cabine ela fica "de ponta" e some.
// Aqui cada tiro vira um tracador que anda (linha curta + brilho na ponta), desenhado a cada quadro.
static float gTrVel = 200.0f;     // metros por segundo
static float gTrTam = 14.0f;      // comprimento do risco (metros)
static int   gTrLigado = 1;
static int   gLogsTr = 0;
typedef void (*AddTraceIP_t)(float* de, float* ate, int arma, void* dono);
typedef void (*AddTraceF_t)(float* de, float* ate, float raio, unsigned tempo, unsigned char brilho);
typedef void (*Corona_t)(unsigned id, void* dono, unsigned char r, unsigned char g, unsigned char b, unsigned char a,
                         const float* pos, float raio, float longe, unsigned char tipo, unsigned char flare,
                         unsigned char refl, unsigned char obst, unsigned char nada, float angulo, bool longa,
                         float perto, bool fade, float velFade, bool soDeBaixo, bool atrasoRefl);
static AddTraceIP_t AddTraceIP_orig;
static AddTraceF_t  AddTraceF;
static Corona_t     RegistraCorona;
struct Tracador { float de[3], dir[3], tam; uint64_t t0; bool vivo; float comp, vel; };
static Tracador gTrac[10];
static int gTiroContador = 0;
static bool gVidroZ = true;        // vidro sem escrever profundidade na primeira pessoa
static bool gTracanteMao = true;   // tracante proprio tambem nas armas de mao

static uint64_t AgoraMs()
{
    timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + ts.tv_nsec / 1000000ull;
}
static bool AeronaveArmada(int modelo)
{
    return modelo == 425 || modelo == 447 || modelo == 476 || modelo == 520 || modelo == 430;
}
// v85: o jogo so desenha os feixes (CBulletTraces::Render) quando a qualidade de efeitos e a maxima.
// Aqui a qualidade vale "maxima" so durante o desenho dos efeitos especiais.
static int gFeixeSempre = 1;    // desenha os feixes em qualquer qualidade grafica
typedef void (*SpecialFXRender_t)();
static SpecialFXRender_t SpecialFXRender_orig;
static char* gFxStruct;
static char* gFxG;
static int   gLogsQual = 0;
static void HookOf_SpecialFXRender()
{
    if (gFeixeSempre && gFxStruct)
    {
        int* q = (int*)(gFxStruct + 8);
        int antigo = *q;
        if (gLogsQual < 2)
        {
            gLogsQual++;
            // diagnostico: valor atual de cada ajuste do jogo (37 entradas de 0x20 bytes) e g_fx
            char b[600]; int n = snprintf(b, sizeof(b), "v85: ajustes do jogo:");
            for (int i = 0; i < 37 && n < 560; i++)
                n += snprintf(b + n, sizeof(b) - n, " %d", *(int*)(gFxStruct + i * 0x20 + 8));
            Note(b);
            if (gFxG) { snprintf(b, sizeof(b), "v85: g_fx+8=%d", *(int*)(gFxG + 8)); Note(b); }
        }
        if (antigo < 3) *q = 3;
        SpecialFXRender_orig();
        *q = antigo;
        return;
    }
    SpecialFXRender_orig();
}

// v85: os demais tiros (armas de mao, drive-by, aeronaves de NPC) ficam mais visiveis, como na v72
static float gFxRaio = 0.055f;
static int   gFxTempo = 420;
static int   gFxBrilho = 255;
static int   gLogsFx = 0;
static void HookOf_AddTraceF(float* de, float* ate, float raio, unsigned tempo, unsigned char brilho)
{
    if (gLogsFx < 6)
    {
        gLogsFx++;
        char b[160];
        snprintf(b, sizeof(b), "v85: traco comum: raio=%.3f tempo=%u brilho=%u (jogo) -> %.3f %d %d",
                 raio, tempo, (unsigned)brilho, gFxRaio, gFxTempo, gFxBrilho);
        Note(b);
    }
    if (gFxRaio > 0) AddTraceF(de, ate, gFxRaio, (unsigned)gFxTempo, (unsigned char)gFxBrilho);
    else AddTraceF(de, ate, raio, tempo, brilho);
}

static void HookOf_AddTraceIP(float* de, float* ate, int arma, void* dono)
{
    void* pl = FindPlayerPed ? FindPlayerPed(0) : NULL;
    void* vj = FindPlayerVehicle ? FindPlayerVehicle(-1, false) : NULL;
    // o dono do tiro de aeronave pode ser o jogador ou o proprio veiculo
    void* v = (vj && (dono == pl || dono == vj)) ? vj : NULL;
    static int logDono = 0;
    if (vj && logDono < 8)
    {
        logDono++;
        char b[160];
        snprintf(b, sizeof(b), "v85: traco chamado: dono=%s modelo=%d arma=%d",
                 dono == pl ? "jogador" : dono == vj ? "veiculo" : "outro",
                 *(uint16_t*)((char*)vj + 0x26), arma);
        Note(b);
    }
    if (gTrLigado && v && AddTraceF && AeronaveArmada(*(uint16_t*)((char*)v + 0x26)))
    {
        if (gLogsTr < 12)
        {
            gLogsTr++;
            char b[160];
            snprintf(b, sizeof(b), "v85: tiro de aeronave modelo=%d arma=%d de=(%.1f %.1f %.1f) ate=(%.1f %.1f %.1f)",
                     *(uint16_t*)((char*)v + 0x26), arma, de[0], de[1], de[2], ate[0], ate[1], ate[2]);
            Note(b);
        }
        if (true)       // um tracador a cada 2 tiros, como nos pentes reais
        {
            float dx = ate[0] - de[0], dy = ate[1] - de[1], dz = ate[2] - de[2];
            float l = sqrtf(dx * dx + dy * dy + dz * dz);
            if (l > 3.0f)
            {
                if (l > 400.0f) l = 400.0f;
                int k = -1;
                uint64_t velho = ~0ull;
                for (int i = 0; i < 10; i++)
                {
                    if (!gTrac[i].vivo) { k = i; break; }
                    if (gTrac[i].t0 < velho) { velho = gTrac[i].t0; k = i; }
                }
                Tracador& t = gTrac[k];
                float f = 1.0f / sqrtf(dx * dx + dy * dy + dz * dz);
                t.de[0] = de[0]; t.de[1] = de[1]; t.de[2] = de[2];
                t.dir[0] = dx * f; t.dir[1] = dy * f; t.dir[2] = dz * f;
                t.tam = l; t.t0 = AgoraMs(); t.vivo = true; t.comp = gTrTam; t.vel = gTrVel;
            }
        }
        return;      // o traco parado do jogo nao e desenhado
    }
    if (gTracanteMao && AddTraceF && dono == pl && !vj && arma >= 22 && arma <= 34)
    {
        float dx = ate[0] - de[0], dy = ate[1] - de[1], dz = ate[2] - de[2];
        float l = sqrtf(dx * dx + dy * dy + dz * dz);
        if (l > 1.0f)
        {
            if (l > 300.0f) l = 300.0f;
            int k = -1; uint64_t velho = ~0ull;
            for (int i = 0; i < 10; i++)
            {
                if (!gTrac[i].vivo) { k = i; break; }
                if (gTrac[i].t0 < velho) { velho = gTrac[i].t0; k = i; }
            }
            Tracador& t = gTrac[k];
            float f = 1.0f / sqrtf(dx * dx + dy * dy + dz * dz);
            t.de[0] = de[0]; t.de[1] = de[1]; t.de[2] = de[2];
            t.dir[0] = dx * f; t.dir[1] = dy * f; t.dir[2] = dz * f;
            t.tam = l; t.t0 = AgoraMs(); t.vivo = true; t.comp = 3.5f; t.vel = 110.0f;
            static int lm = 0;
            if (lm < 4) { lm++; char b[120]; snprintf(b, sizeof(b), "v85: tracante de mao arma=%d dist=%.1f", arma, l); Note(b); }
            return;
        }
    }
    AddTraceIP_orig(de, ate, arma, dono);
}
// chamado uma vez por quadro (pela camera ativa)
static uint64_t gTrUltimo = 0;
static void DesenharTracadores()
{
    if (!AddTraceF) return;
    uint64_t agora = AgoraMs();
    if (agora - gTrUltimo < 8) return;
    gTrUltimo = agora;
    for (int i = 0; i < 10; i++)
    {
        Tracador& t = gTrac[i];
        if (!t.vivo) continue;
        float cabeca = (float)(agora - t.t0) * 0.001f * t.vel;
        if (cabeca - t.comp > t.tam) { t.vivo = false; continue; }
        float c = cabeca < t.tam ? cabeca : t.tam;
        float r = cabeca - t.comp; if (r < 0) r = 0;
        float a[3] = { t.de[0] + t.dir[0] * r, t.de[1] + t.dir[1] * r, t.de[2] + t.dir[2] * r };
        float b[3] = { t.de[0] + t.dir[0] * c, t.de[1] + t.dir[1] * c, t.de[2] + t.dir[2] * c };
        AddTraceF(a, b, t.comp < 5.0f ? 0.05f : 0.09f, 90, 255);
        static int ld = 0;
        if (ld < 6) { ld++; char lb[140]; snprintf(lb, sizeof(lb), "v85: desenho tracante comp=%.1f cabeca=%.1f", t.comp, cabeca); Note(lb); }
        if (RegistraCorona && cabeca < t.tam)
            RegistraCorona(0x7A7A00 + i, NULL, 255, 210, 90, 230, b, 0.45f, 400.0f, 1, 0, 0, 0, 0, 0.0f, false, 1.5f, false, 15.0f, false, false);
    }
}

static int gVidroModo = 2;      // 0 desligado, 1 so barcos, 2 carros, barcos e helicopteros
static int gVidroAviao = 0;     // 0 mantem, 1 clareia, 2 remove
static int gVidroMoto = 0;      // 0 mantem, 1 clareia, 2 remove
static void LerAjustes(const char* caminho)
{
    FILE* f = fopen(caminho, "r");
    if (!f)
    {
        FILE* w = fopen(caminho, "w");   // cria so quando o arquivo nao existe
        if (w) { fputs(PADRAO, w); fclose(w); }
        f = fopen(caminho, "r");
        if (!f) return;
    }
    char linha[200];
    int n = 0;
    gApe[0] = 0.05f; gApe[1] = 0.06f; gApe[2] = 0.02f; gInclinar = 1.0f; gBaixo = 2.0f; gOlhar = 1.0f;
    while (n < 300 && fgets(linha, sizeof(linha), f))
    {
        for (char* p = linha; *p; p++)
            if (*p == ',') *p = '.';      // aceita 0,10 e 0.10
        float h;
        float tr[3] = { gTrVel, gTrTam, (float)gTrLigado };
        int vm;
        if (sscanf(linha, " vidrozwrite %d", &vm) == 1) { gVidroZ = vm != 0; continue; }
        if (sscanf(linha, " tracantemao %d", &vm) == 1) { gTracanteMao = vm != 0; continue; }
        if (sscanf(linha, " vidroaviao %d", &vm) == 1) { gVidroAviao = vm < 0 ? 0 : vm > 2 ? 2 : vm; continue; }
        if (sscanf(linha, " vidromoto %d", &vm) == 1) { gVidroMoto = vm < 0 ? 0 : vm > 2 ? 2 : vm; continue; }
        if (sscanf(linha, " feixesempre %d", &vm) == 1) { gFeixeSempre = vm != 0; continue; }
        if (sscanf(linha, " vidro %d", &vm) == 1) { gVidroModo = vm < 0 ? 0 : vm > 2 ? 2 : vm; continue; }
        float fx[3] = { gFxRaio, (float)gFxTempo, (float)gFxBrilho };
        if (sscanf(linha, " feixe %f %f %f", &fx[0], &fx[1], &fx[2]) >= 1)
        {
            gFxRaio = fx[0] <= 0 ? 0 : (fx[0] > 0.2f ? 0.2f : fx[0]);
            gFxTempo = (int)(fx[1] < 50 ? 50 : fx[1] > 3000 ? 3000 : fx[1]);
            gFxBrilho = (int)(fx[2] < 0 ? 0 : fx[2] > 255 ? 255 : fx[2]);
            continue;
        }
        if (sscanf(linha, " tracante %f %f %f", &tr[0], &tr[1], &tr[2]) >= 1)
        {
            gTrVel = tr[0] < 50 ? 50 : tr[0] > 2000 ? 2000 : tr[0];
            gTrTam = tr[1] < 1 ? 1 : tr[1] > 60 ? 60 : tr[1];
            gTrLigado = tr[2] != 0;
            continue;
        }
        if (sscanf(linha, " inclinar %f", &h) == 1)
        {
            gInclinar = h > 0 ? (h < 1 ? h : 1) : 0;
            continue;
        }
        if (sscanf(linha, " olhar %f", &h) == 1)
        {
            gOlhar = Limite(h, 5.0f);
            continue;
        }
        if (sscanf(linha, " baixo %f", &h) == 1)
        {
            gBaixo = Limite(h, 2.0f);
            continue;
        }
        float v[3] = { gApe[0], gApe[1], gApe[2] };
        if (sscanf(linha, " ape %f %f %f", &v[0], &v[1], &v[2]) >= 1)
        {
            for (int k = 0; k < 3; k++) gApe[k] = Limite(v[k], 0.5f);
            continue;
        }
        Ajuste a = { 0, 0, 0, 0 };
        if (sscanf(linha, "%d %f %f %f", &a.modelo, &a.frente, &a.altura, &a.inclina) < 2
            || a.modelo <= 0) continue;
        a.frente = Limite(a.frente, 1.0f);
        a.altura = Limite(a.altura, 1.0f);
        a.inclina = Limite(a.inclina, 45.0f);
        gAjustes[n++] = a;
    }
    gNumAjustes = n;
    fclose(f);
}

static bool Ajustar(int modelo, Vec3* pos, Vec3* olhar)
{
    for (int i = 0; i < gNumAjustes; i++)
    {
        if (gAjustes[i].modelo != modelo) continue;
        pos->y += gAjustes[i].frente;
        pos->z += gAjustes[i].altura;
        olhar->z += gAjustes[i].altura;   // mantem a direcao do olhar
        olhar->z -= (olhar->y - pos->y) * tanf(gAjustes[i].inclina * 0.0174532925f);
        return true;
    }
    return false;
}

struct Matrix { float right[3]; uint32_t flags; float up[3]; uint32_t p1;
                float at[3]; uint32_t p2; float pos[3]; uint32_t p3; };

static bool IsBikeModel(int m)
{
    static const int bikes[] = { 448,461,462,463,468,471,481,509,510,521,522,523,581,586 };
    for (unsigned i = 0; i < sizeof(bikes) / sizeof(bikes[0]); i++)
        if (bikes[i] == m) return true;
    return false;
}

static int gLastModel = -1;
static bool gLastHide = false;
static int gLogs = 0;

// destino especial: ponto atras da camera, no lado oposto aos cotovelos
static const int BAIXO = -100;

typedef float (*GetStat_t)(unsigned short);
static GetStat_t GetStat;
static time_t gUltimaLeitura = 0;
static int gLogsApe = 0;
static float gUltimoRecuo = -9.0f;

static void RecarregarAjustes()
{
    time_t agora = time(NULL);
    if (agora - gUltimaLeitura < 2 && agora >= gUltimaLeitura) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/fpsajustes.txt", aml->GetAndroidDataPath());
    LerAjustes(path);
    gUltimaLeitura = agora;
}

static float Fracao(unsigned short qual)
{
    if (!GetStat) return 0;
    float v = GetStat(qual) / 1000.0f;
    return v > 0 ? (v < 1 ? v : 1) : 0;
}

// empurra o corpo desenhado para tras (o mesmo que adiantar a camera)
static void AfastarCorpo(void* ped, void* hier, Matrix* array, int nodes, const char* camMatrix)
{
    RecarregarAjustes();
    float gordo = Fracao(21), musculo = Fracao(23);
    float recuo = gApe[0] + gApe[1] * gordo + gApe[2] * musculo;
    char* m = *(char**)((char*)ped + 0x14);
    if (!m) return;
    const float* frente = (const float*)(m + 0x10);
    float x = frente[0], y = frente[1];
    float len = sqrtf(x * x + y * y);
    if (!(len > 0.3f && len < 1.1f)) return;      // so a direcao no chao
    // so afasta quando a camera olha para baixo: nada olhando para a frente,
    // aumentando aos poucos ate o valor cheio
    float baixo = -((const float*)(camMatrix + 0x10))[2];
    float quanto = (baixo - 0.30f) / 0.50f;
    quanto = quanto > 0 ? (quanto < 1 ? quanto : 1) : 0;

    // antebracos, maos e dedos ficam no lugar (a arma e desenhada a parte);
    // o braco de cima vai so pela metade, para nao esticar de repente
    float peso[100];
    for (int i = 0; i < nodes; i++) peso[i] = 1.0f;
    static const int parado[][2] = { {22,50}, {23,0}, {24,0}, {25,0}, {26,0},
                                     {32,50}, {33,0}, {34,0}, {35,0}, {36,0} };
    for (unsigned k = 0; k < sizeof(parado) / sizeof(parado[0]); k++)
    {
        int i = GetIndex(hier, parado[k][0]);
        if (i >= 0 && i < nodes) peso[i] = parado[k][1] / 100.0f;
    }
    for (int i = 0; i < nodes; i++)
    {
        array[i].pos[0] -= x / len * recuo * quanto * peso[i];
        array[i].pos[1] -= y / len * recuo * quanto * peso[i];
    }
    if (gLogsApe < 20 && fabsf(recuo - gUltimoRecuo) > 0.005f)
    {
        gUltimoRecuo = recuo; gLogsApe++;
        char b[160];
        snprintf(b, sizeof(b), "ape recuo=%.3f gordura=%.2f musculo=%.2f", recuo, gordo, musculo);
        Note(b);
    }
}

static bool IsHeliModel(int m);

static bool IsBoatModel(int m)
{
    static const int b[] = { 430,446,452,453,454,472,473,484,493,539,595 };
    for (unsigned i = 0; i < sizeof(b) / sizeof(b[0]); i++)
        if (b[i] == m) return true;
    return false;
}

// v85: em primeira pessoa dentro de barco, o vidro tira o mar da vista. Tira o vidro (materiais
// com transparencia) so enquanto a camera esta dentro; devolve ao sair. Nao altera arquivos.
typedef void* (*ForAllAtoms_t)(void*, void* (*)(void*, void*), void*);
typedef void* (*ForAllMats_t)(void*, void* (*)(void*, void*), void*);
static ForAllAtoms_t ParaAtomos;
static ForAllMats_t  ParaMateriais;
struct VidroSalvo { uint8_t* cor; uint32_t valor; };
static VidroSalvo gVidros[160];
static int   gNumVidros = 0;
static void* gVidroVeh = NULL;
static void* gVidroClump = NULL;
static int   gLogsVidro = 0;
static int   gVidroClarear = 0;   // 0 = tira o vidro, 1 = deixa o vidro mais claro
static void* VidroMaterial(void* mat, void* dado)
{
    uint8_t* c = (uint8_t*)mat + 4;      // cor RGBA do material
    uint8_t a = c[3];
    if (a != 255 && a != 0 && gNumVidros < 160)
    {
        gVidros[gNumVidros].cor = c;
        gVidros[gNumVidros].valor = *(uint32_t*)c;
        gNumVidros++;
        if (gVidroClarear) { c[0] = 255; c[1] = 255; c[2] = 255; c[3] = (uint8_t)(a / 2 > 8 ? a / 2 : 8); }
        else c[3] = 0;
    }
    return mat;
}
static void* VidroAtomo(void* atomo, void* dado)
{
    void* geo = *(void**)((char*)atomo + 0x18);
    if (geo) ParaMateriais(geo, VidroMaterial, dado);
    return atomo;
}
static void VidroSumir(void* veh, int clarear)
{
    if (!ParaAtomos || !ParaMateriais || !veh) return;
    gVidroClarear = clarear;
    void* clump = *(void**)((char*)veh + 0x18);
    if (!clump || (gVidroVeh == veh && gVidroClump == clump)) return;
    gNumVidros = 0; gVidroVeh = veh; gVidroClump = clump;
    ParaAtomos(clump, VidroAtomo, NULL);
    if (gLogsVidro < 10) { gLogsVidro++; char b[100]; snprintf(b, sizeof(b), "v85: vidro do barco escondido (%d materiais, %s, modelo %d)", gNumVidros, clarear ? "clareado" : "removido", *(uint16_t*)((char*)veh + 0x26)); Note(b); }
}
static void VidroVoltar(void* vehAtual)
{
    if (!gVidroVeh) return;
    void* clumpAtual = gVidroVeh == vehAtual ? *(void**)((char*)vehAtual + 0x18) : NULL;
    // se o barco ainda e o mesmo (mesmo clump), devolve; se nao, so esquece
    if (gVidroVeh == vehAtual ? clumpAtual == gVidroClump : true)
        for (int i = 0; i < gNumVidros; i++) *(uint32_t*)gVidros[i].cor = gVidros[i].valor;
    gNumVidros = 0; gVidroVeh = NULL; gVidroClump = NULL;
}

static bool NaLista(int m, const int* l, int n)
{
    for (int i = 0; i < n; i++) if (l[i] == m) return true;
    return false;
}
// 0 mantem o vidro, 1 clareia, 2 remove
static int VidroAcao(int m)
{
    static const int motos[] = { 448,461,462,463,468,471,521,522,523,581,586, 481,509,510 };
    static const int avioes[] = { 460,476,511,512,513,519,520,553,577,592,593 };
    if (NaLista(m, motos, sizeof(motos) / sizeof(int))) return gVidroMoto;
    if (NaLista(m, avioes, sizeof(avioes) / sizeof(int))) return gVidroAviao;
    if (IsBoatModel(m)) return gVidroModo >= 1 ? 2 : 0;
    return gVidroModo == 2 ? 2 : 0;     // carros, caminhoes e helicopteros
}
// barco mais perto da camera (para quando o CJ esta a pe em cima do barco)
typedef void* (*GetVeiculo_t)(int);
static GetVeiculo_t GetVeiculo;
static void** gPoolVeh;
// v85: o vidro (alpha) escreve profundidade e esconde o que e desenhado depois (mar, feixes, seta da missao).
// Na primeira pessoa dentro de veiculo, desliga a escrita de profundidade so durante o desenho dos alphas.
typedef void (*RwRSS_t)(int, void*);
typedef void (*RenderAlpha_t)();
static RwRSS_t RwRenderStateSetF = NULL;
static RenderAlpha_t RenderAlpha_orig = NULL;
static uint64_t gPrimVeicMs = 0;
static char* gAlphaList = NULL;              // CVisibilityPlugins::m_alphaList
static void* gAtomosPuros[64]; static int gNPuros = 0;     // atomos so de vidro do veiculo do jogador
static void* gCacheVeh = NULL; static void* gCacheClump = NULL;
static int gContVidro, gContOpaco;
static void* ContaMaterial(void* mat, void*)
{
    uint8_t a = *((uint8_t*)mat + 4 + 3);
    if (a == 255) gContOpaco++; else if (a != 0) gContVidro++;
    return mat;
}
static void* ColetaAtomo(void* atomo, void*)
{
    void* geo = *(void**)((char*)atomo + 0x18);
    gContVidro = 0; gContOpaco = 0;
    if (geo && ParaMateriais) ParaMateriais(geo, ContaMaterial, NULL);
    static int lc = 0;
    if (lc < 40) { lc++; char b[100]; snprintf(b, sizeof(b), "v85: atomo vidro=%d opaco=%d", gContVidro, gContOpaco); Note(b); }
    if (gContVidro > 0 && gContOpaco == 0 && gNPuros < 64) gAtomosPuros[gNPuros++] = atomo;
    return atomo;
}
typedef void (*AlphaCB_t)(void*, uint32_t);
static void HookOf_RenderAlpha()
{
    void* vj = FindPlayerVehicle ? FindPlayerVehicle(-1, false) : NULL;
    bool uso = gVidroZ && RwRenderStateSetF && gAlphaList && ParaAtomos && ParaMateriais && vj &&
               gPrimVeicMs && (AgoraMs() - gPrimVeicMs) < 250 &&
               VidroAcao(*(uint16_t*)((char*)vj + 0x26)) == 0;       // so onde o vidro fica
    char* clump = uso ? *(char**)((char*)vj + 0x18) : NULL;
    if (!clump) { RenderAlpha_orig(); return; }
    if (gCacheVeh != vj || gCacheClump != clump)
    {
        gCacheVeh = vj; gCacheClump = clump; gNPuros = 0;
        ParaAtomos(clump, ColetaAtomo, NULL);
        char b[100]; snprintf(b, sizeof(b), "v85: atomos so de vidro=%d (modelo %d)", gNPuros, *(uint16_t*)((char*)vj + 0x26)); Note(b);
    }
    if (gNPuros == 0) { RenderAlpha_orig(); return; }
    char* n = *(char**)(gAlphaList + 0x20);
    int guarda = 0;
    while (n && n != gAlphaList && guarda++ < 4000)
    {
        void* atomo = *(void**)n;
        AlphaCB_t cb = *(AlphaCB_t*)(n + 4);
        uint32_t par = *(uint32_t*)(n + 8);
        bool puro = false;
        for (int i = 0; i < gNPuros; i++) if (gAtomosPuros[i] == atomo) { puro = true; break; }
        if (puro) RwRenderStateSetF(8, (void*)0);
        cb(atomo, par);
        if (puro) RwRenderStateSetF(8, (void*)1);
        n = *(char**)(n + 0xc);
    }
}
static void* BarcoPerto(const float* cam)
{
    if (!gPoolVeh || !*gPoolVeh || !GetVeiculo) return NULL;
    char* pool = (char*)*gPoolVeh;
    char* flags = *(char**)(pool + 4);
    int tam = *(int*)(pool + 8);
    if (!flags || tam <= 0 || tam > 2000) return NULL;
    void* melhor = NULL; float melhorD = 15.0f * 15.0f;
    for (int i = 0; i < tam; i++)
    {
        if (flags[i] < 0) continue;
        void* v = GetVeiculo((i << 8) | (flags[i] & 0xff));
        if (!v) continue;
        if (!IsBoatModel(*(uint16_t*)((char*)v + 0x26))) continue;
        char* m = *(char**)((char*)v + 0x14);
        if (!m) continue;
        const float* p = (const float*)(m + 0x30);
        float dx = p[0] - cam[0], dy = p[1] - cam[1], dz = p[2] - cam[2];
        float d = dx * dx + dy * dy + dz * dz;
        if (d < melhorD) { melhorD = d; melhor = v; }
    }
    return melhor;
}
static void VidroAtualizar(void* alvo, int acao)
{
    if (alvo && acao)
    {
        if (gVidroVeh && gVidroVeh != alvo) VidroVoltar(gVidroVeh);
        VidroSumir(alvo, acao == 1);
    }
    else if (gVidroVeh) VidroVoltar(gVidroVeh);
}
static bool NaLuneta();
static void HookOf_Render(void* ped)
{
    if (NaLuneta() && ped == FindPlayerPed(-1)) return;
    if (ped != FindPlayerPed(-1)) { Render_orig(ped); return; }

    void* veh = FindPlayerVehicle(-1, false);
    int model = veh ? *(uint16_t*)((char*)veh + 0x26) : 0;

    void* clump = *(void**)((char*)ped + 0x18);
    void* hier = clump ? GetHier(clump) : NULL;
    Matrix* array = hier ? *(Matrix**)((char*)hier + 8) : NULL;
    int nodes = hier ? *(int*)((char*)hier + 4) : 0;
    int head = array ? GetIndex(hier, 5) : -1;
    char* camMatrix = *(char**)(Camera + 0x14);

    bool hide = false;
    float dist2 = -1.0f;
    if (head >= 0 && head < nodes && nodes < 100 && camMatrix)
    {
        float* c = (float*)(camMatrix + 0x30);
        float dx = array[head].pos[0] - c[0];
        float dy = array[head].pos[1] - c[1];
        float dz = array[head].pos[2] - c[2];
        dist2 = dx * dx + dy * dy + dz * dz;
        // so esconde com a camera perto (primeira pessoa). A pe e nadando o
        // limite e menor, para nao afetar a camera de terceira pessoa
        const float limite = veh ? 1.2f : 0.6f;
        hide = dist2 < limite * limite;
        // a pe, olhando bem para baixo: deixa a cabeca, que fecha a gola
        if (!veh && -((const float*)(camMatrix + 0x10))[2] > gBaixo) hide = false;
    }

    if ((model != gLastModel || hide != gLastHide) && gLogs < 200)
    {
        gLastModel = model; gLastHide = hide; gLogs++;
        char b[160];
        snprintf(b, sizeof(b), "veiculo=%d cabeca=%d ossos=%d dist2=%.2f esconder=%s",
                 model, head, nodes, dist2, hide ? "sim" : "nao");
        Note(b);
    }

    {
        void* alvo = NULL; int acao = 0;
        if (hide && veh && gVidroModo >= 1) { alvo = veh; acao = VidroAcao(model); }
        else if (hide && !veh && gVidroModo >= 1 && camMatrix)
        {
            alvo = BarcoPerto((const float*)(camMatrix + 0x30));     // a pe em cima de um barco
            if (alvo) acao = 2;
        }
        VidroAtualizar(alvo, acao);
        if (hide && veh) gPrimVeicMs = AgoraMs();
    }

    if (!hide) { Render_orig(ped); return; }

    // encolhe cabeca e tronco, desenha e devolve. Bracos, maos e pernas ficam.
    // {osso a encolher, osso para onde ele vai}
    static const int shrink[][2] = {
        {5,BAIXO}, {6,BAIXO}, {7,BAIXO}, {8,BAIXO},   // cabeca, sobrancelhas, queixo
        {2,BAIXO}, {3,BAIXO}, {4,BAIXO},              // coluna, peito, pescoco
        {301,BAIXO}, {302,BAIXO},                     // peitorais
        {21,23}, {22,23},     // ombro e braco esquerdo -> cotovelo esquerdo
        {31,33}, {32,33},     // ombro e braco direito -> cotovelo direito
    };
    const int N = sizeof(shrink) / sizeof(shrink[0]);
    Matrix saved[N];
    int idx[N];
    float point[N][3];
    int le = GetIndex(hier, 23), re = GetIndex(hier, 33);
    if (le < 0 || le >= nodes || re < 0 || re >= nodes) { Render_orig(ped); return; }
    float low[3];
    float* cam = (float*)(camMatrix + 0x30);
    for (int k = 0; k < 3; k++)
        low[k] = cam[k] - ((array[le].pos[k] + array[re].pos[k]) * 0.5f - cam[k]);

    // guarda tudo antes de mudar qualquer osso
    // moto/bicicleta/barco: lista inteira. Outros veiculos: so os 4 primeiros (cabeca)
    const int usar = (IsBikeModel(model) || IsBoatModel(model)) ? N : 4;
    for (int i = 0; i < N; i++)
    {
        if (i >= usar) { idx[i] = -1; continue; }
        idx[i] = GetIndex(hier, shrink[i][0]);
        bool isLow = shrink[i][1] == BAIXO;
        int to = isLow ? 0 : GetIndex(hier, shrink[i][1]);
        if (idx[i] < 0 || idx[i] >= nodes || to < 0 || to >= nodes) { idx[i] = -1; continue; }
        saved[i] = array[idx[i]];
        memcpy(point[i], isLow ? low : array[to].pos, sizeof(point[i]));
    }
    // a pe/nadando: recolhe a cabeca para dentro do pescoco, o que mantem a gola
    // fechada (com NaN ficava um buraco e dava para ver dentro do corpo)
    int pescoco = veh ? -1 : GetIndex(hier, 4);
    float gola[3] = { 0, 0, 0 };
    if (pescoco >= 0 && pescoco < nodes) memcpy(gola, array[pescoco].pos, sizeof(gola));
    else pescoco = -1;
    for (int i = 0; i < N; i++)
    {
        if (idx[i] < 0) continue;
        Matrix* m = &array[idx[i]];
        if (pescoco >= 0)
        {
            memset(m->right, 0, sizeof(m->right));
            memset(m->up, 0, sizeof(m->up));
            memset(m->at, 0, sizeof(m->at));
            memcpy(m->pos, gola, sizeof(gola));
            continue;
        }
        // posicao invalida (NaN): o chip grafico descarta todo triangulo
        // ligado a este osso, sem deixar fio entre o braco e o tronco
        for (int k = 0; k < 3; k++)
            m->right[k] = m->up[k] = m->at[k] = m->pos[k] = __builtin_nanf("");
    }
    // a pe: guarda o esqueleto inteiro, afasta o corpo, desenha e devolve
    static Matrix inteiro[100];
    RecarregarAjustes();
    const bool afastar = !veh && (gApe[0] != 0 || gApe[1] != 0 || gApe[2] != 0);
    if (afastar)
    {
        memcpy(inteiro, array, nodes * sizeof(Matrix));
        AfastarCorpo(ped, hier, array, nodes, camMatrix);
    }
    Render_orig(ped);
    if (afastar) memcpy(array, inteiro, nodes * sizeof(Matrix));
    for (int i = 0; i < N; i++)
        if (idx[i] >= 0) array[idx[i]] = saved[i];
}

// ---- helicopteros: a camera acompanha o corpo do CJ ----
// O desenho do CJ anota onde esta o peito dele (em relacao ao proprio CJ) e a
// camera soma o quanto ele saiu da posicao sentado e parado.
static bool IsHeliModel(int m)
{
    static const int h[] = { 417,425,447,469,487,488,497,548,563,          // helicopteros
                             460,476,511,512,513,519,520,553,577,592,593 }; // avioes
    for (unsigned i = 0; i < sizeof(h) / sizeof(h[0]); i++)
        if (h[i] == m) return true;
    return false;
}

// m = matriz do CJ (direita, frente, cima, posicao); osso = posicao no mundo
// ---- helicopteros: a imagem inclina e vira junto com a aeronave ----
// Depois que o jogo calcula a camera presa, troca o "lado de cima" dela pelo do
// helicoptero. So escreve se os valores lidos tiverem cara de camera.
#define CAM_FRENTE 0x168
#define CAM_CIMA   0x18C
typedef void (*CamProc_t)(void*);
static CamProc_t CamProc_orig;
static time_t gCamPresa = 0;        // ultima vez que o script prendeu a camera

static float Pto(const float* a, const float* b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
static bool Unitario(const float* v) { float n = Pto(v, v); return n > 0.98f && n < 1.02f; }
static bool CaraDeCamera(const float* frente, const float* cima)
{
    return Unitario(frente) && Unitario(cima) && fabsf(Pto(frente, cima)) < 0.05f;
}

// mistura o cima da camera com o do veiculo e deixa em angulo reto com a frente
static bool Inclinar(const float* frente, float* cima, const float* veiculo, float forca)
{
    float c[3];
    for (int k = 0; k < 3; k++) c[k] = cima[k] + (veiculo[k] - cima[k]) * forca;
    float d = Pto(c, frente);
    for (int k = 0; k < 3; k++) c[k] -= frente[k] * d;
    float n = sqrtf(Pto(c, c));
    if (!(n > 0.1f)) return false;
    for (int k = 0; k < 3; k++) cima[k] = c[k] / n;
    return true;
}

static void InclinarCamera(void* cam, void* veh)
{
    if (gInclinar <= 0 || !IsHeliModel(*(uint16_t*)((char*)veh + 0x26))) return;
    char* m = *(char**)((char*)veh + 0x14);
    if (!m) return;
    const float* acima = (const float*)(m + 0x20);
    float* frente = (float*)((char*)cam + CAM_FRENTE);
    float* cima = (float*)((char*)cam + CAM_CIMA);
    bool ok = CaraDeCamera(frente, cima) && Unitario(acima);
    static int logs = 0;
    static bool ultimo = false;
    if (logs < 6 && (logs == 0 || ok != ultimo))
    {
        logs++; ultimo = ok;
        char t[220];
        snprintf(t, sizeof(t), "inclinar: %s frente=%.2f %.2f %.2f cima=%.2f %.2f %.2f",
                 ok ? "OK" : "valores nao conferem",
                 frente[0], frente[1], frente[2], cima[0], cima[1], cima[2]);
        Note(t);
    }
    if (ok) Inclinar(frente, cima, acima, gInclinar);
}

// ---- olhar livre dentro dos veiculos ----
// Arrastar o dedo gira so a visao; depois de 1 s sem toque ela volta para a frente.
typedef bool (*Tocou_t)(int, float*, int);
typedef bool (*Botao_t)(void*, bool);
static Tocou_t Tocou;
static Botao_t BotaoEsq, BotaoDir;
static void* (*PegarPad)(int);

#define REGIAO_OLHAR 175          // widget que o proprio jogo usa para girar a camera
#define GRAUS_POR_UNIDADE 0.04f

static float gGiro = 0, gSobe = 0;          // graus: giro + = direita, sobe + = cima
static long long gUltimoQuadro = 0, gUltimoToque = 0;
static void* gVeiculoOlhar = NULL;
static int gLogsOlhar = 0;
static bool gTocando = false;

static long long Agora()
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// gira frente e cima da camera: primeiro para os lados, depois para cima/baixo
static void Girar(float* frente, float* cima, float giro, float sobe)
{
    const float rad = 3.14159265f / 180.0f;
    float lado[3] = { frente[1]*cima[2] - frente[2]*cima[1],      // direita
                      frente[2]*cima[0] - frente[0]*cima[2],
                      frente[0]*cima[1] - frente[1]*cima[0] };
    float cg = cosf(giro * rad), sg = sinf(giro * rad);
    float cs = cosf(sobe * rad), ss = sinf(sobe * rad);
    for (int k = 0; k < 3; k++)
    {
        float f = frente[k] * cg + lado[k] * sg;
        float u = cima[k];
        frente[k] = f * cs + u * ss;
        cima[k] = u * cs - f * ss;
    }
}

static void OlharLivre(void* cam, void* veh)
{
    if (!Tocou || gOlhar == 0) return;
    long long agora = Agora();
    long long dt = agora - gUltimoQuadro;
    if (veh != gVeiculoOlhar || dt > 500)      // entrou agora, pausou, etc.
    {
        gVeiculoOlhar = veh; gGiro = gSobe = 0; gUltimoToque = 0; dt = 16;
        gUltimoQuadro = agora - dt;
    }
    if (dt >= 5)                               // uma vez por quadro
    {
        gUltimoQuadro = agora;
        float v[2] = { 0, 0 };
        bool toque = Tocou(REGIAO_OLHAR, v, 1);
        if (toque && !(fabsf(v[0]) <= 128 && fabsf(v[1]) <= 128)) toque = false;

        int lado = 0;                          // botoes de tiro viram a visao
        void* pad = PegarPad ? PegarPad(0) : NULL;
        if (pad && BotaoEsq && BotaoDir && !IsHeliModel(*(uint16_t*)((char*)veh + 0x26)))
        {
            if (BotaoEsq(pad, true)) lado = -1;
            else if (BotaoDir(pad, true)) lado = 1;
        }

        float passo = dt * 0.008f;             // suavidade da volta
        if (passo > 1) passo = 1;
        if (toque)
        {
            gGiro += v[0] * GRAUS_POR_UNIDADE * gOlhar;
            gSobe -= v[1] * GRAUS_POR_UNIDADE * gOlhar;
            if (gGiro > 180) gGiro = 180;
            if (gGiro < -180) gGiro = -180;
            if (gSobe > 40) gSobe = 40;
            if (gSobe < -40) gSobe = -40;
            gUltimoToque = agora;
        }
        else if (lado)
        {
            gGiro += (lado * 90.0f - gGiro) * passo;
            gSobe -= gSobe * passo;
            gUltimoToque = 0;                  // soltou o botao: volta na hora
        }
        else if (agora - gUltimoToque > 1000)
        {
            gGiro -= gGiro * passo * 0.7f;
            gSobe -= gSobe * passo * 0.7f;
        }

        if (toque && !gTocando && gLogsOlhar < 15)
        {
            gLogsOlhar++;
            char t[120];
            snprintf(t, sizeof(t), "olhar: toque dx=%.0f dy=%.0f", v[0], v[1]);
            Note(t);
        }
        gTocando = toque;
    }

    if (fabsf(gGiro) < 0.1f && fabsf(gSobe) < 0.1f) return;
    float* frente = (float*)((char*)cam + CAM_FRENTE);
    float* cima = (float*)((char*)cam + CAM_CIMA);
    if (CaraDeCamera(frente, cima)) Girar(frente, cima, gGiro, gSobe);
}

static int ArmaNaMao(void* ped);
static int gChamadasLuta = 0, gLogsCamProc = 0;
static long long gUltCamProc = 0;
static long long Agora();
// Diagnostico (v58): na luta, o jogo chama o calculo da camera presa? E o resultado acompanha o corpo?
static void VerCamProcLuta(void* cam)
{
    void* cj = FindPlayerPed(-1);
    if (!cj || gLogsCamProc >= 80) return;
    int a = ArmaNaMao(cj);
    if (a < 0 || a > 15) return;
    gChamadasLuta++;
    char* m = *(char**)((char*)cj + 0x14);
    if (!m) return;
    const float* f = (const float*)(m + 0x10);
    const float* c = (const float*)((char*)cam + CAM_FRENTE);
    float fl = sqrtf(f[0] * f[0] + f[1] * f[1]), cl = sqrtf(c[0] * c[0] + c[1] * c[1]);
    if (fl < 0.3f || cl < 0.3f) return;
    float dot = (f[0] * c[0] + f[1] * c[1]) / (fl * cl);
    if (dot > 1) dot = 1;
    if (dot < -1) dot = -1;
    float ang = acosf(dot) * 57.2958f;
    long long t = Agora();
    if (ang < 25.0f || t - gUltCamProc < 250) return;
    gUltCamProc = t;
    gLogsCamProc++;
    void* seguida = *(void**)(Camera + 0x8dc);
    char b[220];
    snprintf(b, sizeof(b), "v85: camproc luta chamadas=%d angulo=%.0f seguida=%s script=%d corpo=(%.2f %.2f) frente=(%.2f %.2f) cam=%p",
             gChamadasLuta, ang, seguida == cj ? "CJ" : "outra", (int)Camera[0x29],
             f[0] / fl, f[1] / fl, c[0] / cl, c[1] / cl, cam);
    Note(b);
}

static int gCamProcChamadas = 0;
static long long gUltCamProcChamada = 0;
static void HookOf_CamProc(void* cam)
{
    CamProc_orig(cam);
    {
        unsigned at = (uint8_t)Camera[0x57];
        if (at < 3 && (char*)cam == Camera + 0x170 + at * 0x210) { gCamProcChamadas++; gUltCamProcChamada = Agora(); }
    }
    VerCamProcLuta(cam);
    if (time(NULL) - gCamPresa > 1) return;
    void* veh = FindPlayerPed(-1) ? FindPlayerVehicle(-1, false) : NULL;
    if (!veh) return;
    InclinarCamera(cam, veh);
    OlharLivre(cam, veh);
}

typedef void (*Attach_t)(void*, void*, void*, Vec3*, Vec3*, float, short, int);
static Attach_t Attach_orig;
static int gUltimoCam = -1;
static int gLogsCam = 0;

// v85: camera de moto e bicicleta. Antes o script fazia esta conta chamando funcoes do jogo,
// o que fechava o jogo quando havia outro script CLEO instalado. A conta e a mesma.
typedef void (*OssoPos_t)(void*, float*, unsigned, bool);
static OssoPos_t OssoPos;                    // CPed::GetBonePosition
static long long Agora();
static float gMotoSuave[3];
static long long gMotoEm = 0;
static bool gLogMoto = false;

static bool CameraDeMoto(void* cj, int modelo, Vec3* pos, Vec3* olhar)
{
    if (!OssoPos || !IsBikeModel(modelo)) return false;
    const char* m = *(char**)((char*)cj + 0x14);
    if (!m) return false;
    float osso[3] = { 0, 0, 0 };
    OssoPos(cj, osso, 4, true);              // parte de cima do tronco
    const float* o = (const float*)(m + 0x30);
    float d[3] = { osso[0] - o[0], osso[1] - o[1], osso[2] - o[2] };
    if (!(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 4.0f)) return false;
    float local[3];                          // direita, frente, cima do proprio CJ
    for (int e = 0; e < 3; e++)
    {
        const float* eixo = (const float*)(m + e * 0x10);
        local[e] = d[0] * eixo[0] + d[1] * eixo[1] + d[2] * eixo[2];
    }
    long long agora = Agora();
    bool novo = agora - gMotoEm > 500;       // acabou de subir
    gMotoEm = agora;
    for (int k = 0; k < 3; k++)
        gMotoSuave[k] = novo ? local[k] : gMotoSuave[k] + (local[k] - gMotoSuave[k]) * 0.3f;
    pos->x = gMotoSuave[0];
    pos->y = gMotoSuave[1] - 0.19f;
    pos->z = gMotoSuave[2] + 0.08f;
    olhar->x = 0.0f; olhar->y = 180.0f; olhar->z = -31.3389f;
    if (!gLogMoto)
    {
        gLogMoto = true;
        char t[140];
        snprintf(t, sizeof(t), "v85: camera de moto OK modelo=%d tronco=%.2f %.2f %.2f",
                 modelo, local[0], local[1], local[2]);
        Note(t);
    }
    return true;
}

// o script chama isto para prender a camera ao CJ; aqui somamos o ajuste
static void HookOf_Attach(void* cam, void* alvo, void* preso, Vec3* pos, Vec3* olhar,
                          float tilt, short troca, int quem)
{
    void* cj = FindPlayerPed(-1);
    void* veh = cj ? FindPlayerVehicle(-1, false) : NULL;
    if (!veh || !pos || !olhar || (preso != cj && alvo != cj))
    {
        Attach_orig(cam, alvo, preso, pos, olhar, tilt, troca, quem);
        return;
    }
    int modelo = *(uint16_t*)((char*)veh + 0x26);

    RecarregarAjustes();

    Vec3 p = *pos, o = *olhar;       // copias: nao mexe nos valores do jogo
    if (preso == cj) CameraDeMoto(cj, modelo, &p, &o);
    bool mudou = Ajustar(modelo, &p, &o);
    gCamPresa = time(NULL);

    if (modelo != gUltimoCam && gLogsCam < 100)
    {
        gUltimoCam = modelo; gLogsCam++;
        char b[220];
        snprintf(b, sizeof(b),
                 "camera modelo=%d ajuste=%s pos=%.2f %.2f %.2f olhar=%.2f %.2f %.2f",
                 modelo, mudou ? "sim" : "nao", p.x, p.y, p.z, o.x, o.y, o.z);
        Note(b);
    }
    Attach_orig(cam, alvo, preso, &p, &o, tilt, troca, quem);
}

// ---- pulo em primeira pessoa ----
// O script usa a camera do lanca-foguetes (modo 8) e o jogo nao deixa pular nela.
// So no quadro em que o botao de pulo e apertado, fingimos a camera normal (modo 4).
typedef void* (*GetPad_t)(int);
typedef bool (*JumpJustDown_t)(void*);
typedef bool (*ProcessPed_t)(void*, void*);
static GetPad_t GetPad;
static JumpJustDown_t JumpJustDown;
static ProcessPed_t ProcessPed_orig;
static uintptr_t gBaseLib = 0;
static int gLogsPulo = 0;

// ---- rifle de precisao em primeira pessoa ----
// O script segura a camera (modo 8) e forca o campo de visao, entao o jogo nao consegue
// usar a camera da luneta. Enquanto o CJ mira com o rifle, devolvemos a camera ao jogo.
#define ARMA_RIFLE 34
typedef void (*TakeControl_t)(void*, void*, short, short, int);
typedef void (*LerpFOV_t)(void*, float, float, float, bool);
typedef void (*Mira_t)();
typedef void (*Devolver_t)(void*);
static TakeControl_t TakeControl_orig;
static LerpFOV_t LerpFOV_orig;
static Mira_t Mira_orig;
static Devolver_t Devolver;
static bool gLuneta = false;
static int gArmaLuneta = 0;
static int gLogsLuneta = 0;
static bool NaLuneta() { return gLuneta; }

static int ArmaNaMao(void* ped)
{
    int vaga = *(signed char*)((char*)ped + 0x71c);
    if (vaga < 0 || vaga > 12) return 0;
    return *(int*)((char*)ped + 0x5a4 + vaga * 0x1c);
}

// TheCamera (libGTASA 2.00): +0x7b4 modo de mira pedido (7 = luneta), +0x29 camera do jogo,
// +0xbc0 modo pedido pelo script, +0x8dc quem a camera segue
static int gModoLuneta = 7;   // 7 = luneta do rifle de precisao, 46 = camera fotografica
static bool PedindoLuneta() { return *(uint16_t*)(Camera + 0x7b4) == gModoLuneta; }
static bool CameraDoScript(void* ped)
{
    return Camera[0x29] == 0 && *(uint16_t*)(Camera + 0xbc0) == 8 && *(void**)(Camera + 0x8dc) == ped;
}

static void NotaLuneta(const char* o)
{
    if (gLogsLuneta >= 30) return;
    gLogsLuneta++;
    Note(o);
}

typedef bool (*SairMira_t)(void*);
typedef void (*Metodo_t)(void*);
static SairMira_t SairDaMira;
static Metodo_t SoltarAlvo, LimparModo;
static int gSemPedido = 0, gLogsEstado = 0;
static char gEstadoAntes[100] = "";

// registra no log cada mudanca de estado da camera com o rifle na mao
static void VerEstado(void* ped, int arma)
{
    if ((arma != ARMA_RIFLE && arma != 43) || gLogsEstado >= 80) return;
    unsigned ativa = (uint8_t)Camera[0x57];
    if (ativa > 2) return;
    char e[100];
    snprintf(e, sizeof(e), "arma%d: pedido=%d camera=%d jogo=%d script=%d luneta=%d",
             arma, *(uint16_t*)(Camera + 0x7b4), *(uint16_t*)(Camera + ativa * 0x210 + 0x17e),
             Camera[0x29], *(uint16_t*)(Camera + 0xbc0), gLuneta);
    if (strcmp(e, gEstadoAntes) == 0) return;
    strcpy(gEstadoAntes, e);
    gLogsEstado++;
    Note(e);
}

// ---- mesma animacao de mira em qualquer nivel de habilidade ----
// O jogo troca o grupo de animacao (shotgunbad->shotgun, riflebad->rifle, ...) quando a
// habilidade sobe. Aqui todos os niveis passam a usar o grupo "bom", entao so ele precisa
// ser ajustado nos .ifp. O campo do grupo e achado comparando a AK nivel 0 com o nivel 1.
typedef void* (*PegaInfo_t)(int, signed char);
static PegaInfo_t PegaInfo;
typedef signed char (*PegaSkill_t)(void*, int);
static PegaSkill_t PegaSkill;
static int gLogsSkill = 0;
static char gSkillAntes[100] = "";
static int gTentativasGrupos = 0;
static int gCampoGrupo = -1;
static int gRegravacoes = 0;
static void TrocarGrupos(int* trocados)
{
    static const int ruim[] = { 12, 20, 22, 24, 26 };
    static const int bom[]  = { 11, 19, 21, 23, 25 };
    int n = 0;
    for (int arma = 22; arma <= 38; arma++)
        for (int h = 0; h < 4; h++)
        {
            uint32_t* w = (uint32_t*)PegaInfo(arma, (signed char)h);
            if (!w) continue;
            for (int k = 0; k < 5; k++)
                if (w[gCampoGrupo] == (uint32_t)ruim[k]) { ((uint8_t*)&w[gCampoGrupo])[0] = (uint8_t)bom[k]; n++; }
        }
    *trocados = n;
}

// Roda a cada quadro. Ao carregar outro save o jogo le o weapon.dat de novo e a tabela
// volta ao original, entao conferimos sempre e regravamos quando preciso.
static void UnificarGrupos()
{
    if (!PegaInfo) return;
    if (gCampoGrupo >= 0)
    {
        uint32_t* ak = (uint32_t*)PegaInfo(30, 0);
        if (!ak || ak[gCampoGrupo] != 26) return;
        int n = 0;
        TrocarGrupos(&n);
        if (n > 0 && gRegravacoes < 20)
        {
            gRegravacoes++;
            char m[100];
            snprintf(m, sizeof(m), "v85: grupos regravados apos recarregar (trocados=%d, vez %d)", n, gRegravacoes);
            Note(m);
        }
        return;
    }
    if (gTentativasGrupos > 3000) return;
    gTentativasGrupos++;
    uint32_t* e[4];
    for (int h = 0; h < 4; h++) e[h] = (uint32_t*)PegaInfo(30, (signed char)h);
    if (!e[0]) return;
    int off = -1;
    for (int i = 0; i < 28 && off < 0; i++)
    {
        bool tem26 = false, tem25 = false;
        for (int h = 0; h < 4; h++) if (e[h]) { tem26 |= e[h][i] == 26; tem25 |= e[h][i] == 25; }
        if (tem26 && tem25) off = i;
    }
    if (off < 0) return;
    gCampoGrupo = off;
    int n = 0;
    TrocarGrupos(&n);
    char m[100];
    snprintf(m, sizeof(m), "v85: grupos de mira unificados OK (campo=0x%x trocados=%d)", off * 4, n);
    Note(m);
}

// ---- diagnostico do combate corpo a corpo ----
// Registra a direcao do corpo e a da camera (no plano do chao) quando divergem, para saber
// se a camera fica parada enquanto o jogo vira o corpo para o inimigo.
static int gLogsLuta = 0, gLogsLutaBatida = 0;
static long long gUltLuta = 0, gUltBatida = 0;
static void VerLuta(void* ped)
{
    if (gLogsLuta >= 300 && gLogsLutaBatida >= 40) return;
    int a = ArmaNaMao(ped);
    if (a < 0 || a > 15) return;
    unsigned ativa = (uint8_t)Camera[0x57];
    if (ativa > 2) return;
    char* cam = Camera + 0x170 + ativa * 0x210;
    char* m = *(char**)((char*)ped + 0x14);
    if (!m) return;
    long long t = Agora();
    if (t - gUltLuta < 120) return;
    gUltLuta = t;
    const float* f = (const float*)(m + 0x10);
    const float* c = (const float*)(cam + 0x168);
    float fl = sqrtf(f[0] * f[0] + f[1] * f[1]), cl = sqrtf(c[0] * c[0] + c[1] * c[1]);
    if (fl < 0.3f || cl < 0.3f) return;
    float dot = (f[0] * c[0] + f[1] * c[1]) / (fl * cl);
    if (dot > 1) dot = 1;
    if (dot < -1) dot = -1;
    float cruz = f[0] * c[1] - f[1] * c[0];
    float ang = acosf(dot) * 57.2958f * (cruz < 0 ? -1.0f : 1.0f);
    bool diverge = fabsf(ang) > 20.0f;
    bool batida = !diverge && t - gUltBatida > 1000;
    if (!diverge && !(batida && gLogsLutaBatida < 40)) return;
    char b[200];
    snprintf(b, sizeof(b), "v85: luta arma=%d corpo=(%.2f %.2f) camera=(%.2f %.2f) angulo=%.0f modo=%d giro=%.2f %.2f %s",
             a, f[0] / fl, f[1] / fl, c[0] / cl, c[1] / cl, ang, *(uint16_t*)(cam + 0x0e),
             *(float*)((char*)ped + 0x55c), *(float*)((char*)ped + 0x560), diverge ? "DIVERGE" : "ok");
    if (diverge) { if (gLogsLuta >= 300) return; gLogsLuta++; }
    else { gLogsLutaBatida++; gUltBatida = t; }
    Note(b);
}

// ---- luta: a camera segue o corpo quando o jogo para de recalcula-la ----
// Durante a luta o jogo deixa de recalcular a camera presa; ela fica na ultima direcao e o corpo
// vira sozinho para o inimigo. Se o calculo normal parou (e estava rodando ha instantes), apontamos
// a camera na direcao do corpo, mantendo a inclinacao vertical.
static int gSeguirVisto = 0, gSeguirLogs = 0;
static bool gSeguirParado = false;
static void SeguirLuta(void* ped)
{
    int a = ArmaNaMao(ped);
    bool chamou = gCamProcChamadas != gSeguirVisto;
    gSeguirVisto = gCamProcChamadas;
    if (a < 0 || a > 15) return;
    static int cont = 0;
    if ((++cont % 120) == 1 && gSeguirLogs < 60)
    {
        char b[120]; snprintf(b, sizeof(b), "v85: camproc chamadas=%d (neste quadro: %s)", gCamProcChamadas, chamou ? "sim" : "nao");
        Note(b);
    }
    if (chamou) return;
    unsigned ativa = (uint8_t)Camera[0x57];
    if (ativa > 2) return;
    char* cam = Camera + 0x170 + ativa * 0x210;
    if (*(uint16_t*)(cam + 0x0e) != 8) return;
    char* m = *(char**)((char*)ped + 0x14);
    if (!m) return;
    const float* f = (const float*)(m + 0x10);
    float* c = (float*)(cam + 0x168);
    float fl = sqrtf(f[0] * f[0] + f[1] * f[1]), cl = sqrtf(c[0] * c[0] + c[1] * c[1]);
    if (fl < 0.3f || cl < 0.1f) return;
    float dot = (f[0] * c[0] + f[1] * c[1]) / (fl * cl);
    // matriz que o jogo usa para desenhar (TheCamera+0x14): frente em +0x10, direita +0x00, cima +0x20
    float* cm = Camera ? *(float**)(Camera + 0x14) ? (float*)*(char**)(Camera + 0x14) : NULL : NULL;
    float mdot = 1.0f;
    if (cm)
    {
        float ml = sqrtf(cm[4] * cm[4] + cm[5] * cm[5]);
        if (ml > 0.1f) mdot = (f[0] * cm[4] + f[1] * cm[5]) / (fl * ml);
    }
    // ponto de mira local (relativo ao corpo) que o script grava: Camera+0x8c8. Guardamos o ultimo valor
    // com a camera alinhada ao corpo, para restaurar durante a luta.
    static float okAlvo[3]; static bool temOk = false;
    float* alvo = (float*)(Camera + 0x8c8);
    float* desl = (float*)(Camera + 0x8bc);
    if (dot > 0.99f && mdot > 0.99f)
    {
        okAlvo[0] = alvo[0]; okAlvo[1] = alvo[1]; okAlvo[2] = alvo[2]; temOk = true;
        return;                                    // menos de uns 8 graus nos dois: deixa
    }
    float k = 1.0f - c[2] * c[2];
    if (k < 0.01f) return;
    k = sqrtf(k);
    if (gSeguirLogs < 30)
    {
        gSeguirLogs++;
        char b[160];
        snprintf(b, sizeof(b), "v85: seguindo luta angulo=%.0f matriz=%.0f corpo=(%.2f %.2f) camera=(%.2f %.2f) matriz=(%.2f %.2f)",
                 acosf(dot) * 57.2958f, acosf(mdot > 1 ? 1 : mdot < -1 ? -1 : mdot) * 57.2958f, f[0] / fl, f[1] / fl, c[0] / cl, c[1] / cl,
                 cm ? cm[4] : 0.f, cm ? cm[5] : 0.f);
        Note(b);
        {
            char t[200];
            snprintf(t, sizeof(t), "v85: alvo=(%.2f %.2f %.2f) desloc=(%.2f %.2f %.2f) ultimo ok=(%.2f %.2f %.2f) %s",
                     alvo[0], alvo[1], alvo[2], desl[0], desl[1], desl[2], okAlvo[0], okAlvo[1], okAlvo[2], temOk ? "tem" : "sem");
            Note(t);
        }
        // v85: procura o angulo guardado que o jogo usa para refazer a direcao da camera
        static int hold[40]; static int nhold = 0;
        if (false)
        {
            float cx = c[0] / cl, cy = c[1] / cl;
            float cand[8] = { atan2f(-cx, cy), atan2f(cy, cx), atan2f(cx, cy), atan2f(-cy, cx), 0, 0, 0, 0 };
            for (int i = 0; i < 4; i++) cand[4 + i] = -cand[i];
            for (int off = 0; off < 0xd00 && nhold < 40; off += 4)
            {
                float v = *(float*)(Camera + off);
                if (!(v == v) || fabsf(v) < 0.1f || fabsf(v) > 7.0f) continue;
                for (int i = 0; i < 8; i++)
                    if (fabsf(v - cand[i]) < 0.004f)
                    {
                        hold[nhold++] = off;
                        char t[100]; snprintf(t, sizeof(t), "v85: candidato +0x%x=%.3f (tipo %d)", off, v, i);
                        Note(t); break;
                    }
            }
            char t[100]; snprintf(t, sizeof(t), "v85: %d candidatos; corpo tipo0=%.3f tipo1=%.3f", nhold,
                                  atan2f(-f[0], f[1]), atan2f(f[1], f[0]));
            Note(t);
        }
        if (false)
        {
            for (int i = 0; i < nhold; i++)
            {
                char t[100]; snprintf(t, sizeof(t), "v85: depois +0x%x=%.3f", hold[i], *(float*)(Camera + hold[i]));
                Note(t);
            }
            char t[100]; snprintf(t, sizeof(t), "v85: corpo agora tipo0=%.3f tipo1=%.3f", atan2f(-f[0], f[1]), atan2f(f[1], f[0]));
            Note(t);
        }
    }
    if (temOk) { alvo[0] = okAlvo[0]; alvo[1] = okAlvo[1]; alvo[2] = okAlvo[2]; }   // camera volta a olhar para a frente do corpo
    c[0] = f[0] / fl * k;
    c[1] = f[1] / fl * k;
    if (cm)
    {
        // frente = horizontal do corpo + a inclinacao que a matriz ja tinha; direita = frente x cima(0,0,1); cima = direita x frente
        float fz = cm[6];
        float kk = 1.0f - fz * fz; if (kk < 0.01f) return;
        kk = sqrtf(kk);
        float fx = f[0] / fl * kk, fy = f[1] / fl * kk;
        float rx = fy, ry = -fx, rl = sqrtf(rx * rx + ry * ry);
        rx /= rl; ry /= rl;
        cm[0] = rx; cm[1] = ry; cm[2] = 0.0f;
        cm[4] = fx; cm[5] = fy; cm[6] = fz;
        cm[8] = ry * fz; cm[9] = -rx * fz; cm[10] = rx * fy - ry * fx;
    }
}

// ---- v85: luta, dentro do calculo da camera ----
// CCam::Process monta a direcao da camera a cada quadro. Logo depois dele, antes de o jogo usar o
// resultado, apontamos a camera para o inimigo vivo mais proximo, so enquanto ha luta de verdade
// (botao de ataque apertado ha pouco). Se o jogador mexe a camera com o dedo, solta ate o proximo golpe.
typedef void (*CCamProcess_t)(void*);
typedef int  (*PadBotao_t)(void*);
typedef bool (*PedViva_t)(void*);
static CCamProcess_t CCamProcess_orig;
static PadBotao_t PadMeleeHeld, PadMeleeJust;
static PedViva_t PedViva;
static void** gPoolPed;
static int gLutaCam = 0;
static bool gLutaTrava = false, gLutaSuprime = false;
static long long gLutaAte = 0;
static void* gLutaAlvo = NULL;

static float VidaDe(void* p)
{
    float v = *(float*)((char*)p + 0x544);
    if (!(v == v) || v < 0 || v > 1000) return 100.0f;
    return v;
}

// Escolhe o inimigo a seguir. Quem ja esta sendo seguido continua sendo o alvo enquanto estiver vivo e
// perto (assim o CJ nao vira para outro no meio da briga). Sem alvo, escolhe entre os que estao a menos
// de 3,6 m e dentro de uns 120 graus de cada lado do corpo: menos vida primeiro, depois o mais perto.
typedef void* (*TarefaLuta_t)(void*);
static TarefaLuta_t TarefaLuta, ProcurarAlvo;
static const char* gFonteAlvo = "proprio";
static int gLogsTarefa = 0;
static long long gUltLogTarefa = 0;
static const char* gMotivo = "";

// Pergunta ao proprio jogo com quem o CJ esta lutando (a tarefa de luta guarda o alvo do golpe).
// O campo do alvo (+0x1c da tarefa) e uma conclusao a partir do codigo; o log mostra se confere.
static void* AlvoDoJogo(void* cj, char* objs, int8_t* usados, int tam, void* nosso)
{
    if (!TarefaLuta) return NULL;
    char* intel = *(char**)((char*)cj + 0x440);
    if (!intel) return NULL;
    char* tarefa = (char*)TarefaLuta(intel);
    if (!tarefa) return NULL;
    void* achado = NULL;
    long long t = Agora();
    bool logar = gLogsTarefa < 40 && t - gUltLogTarefa > 400;
    char b[260]; int n = 0;
    if (logar) n = snprintf(b, sizeof(b), "v85: tarefa de luta:");
    for (int off = 0x08; off <= 0x30; off += 4)
    {
        uintptr_t v = *(uintptr_t*)(tarefa + off);
        long d = (long)(v - (uintptr_t)objs);
        if (d >= 0 && d % 0x7cc == 0 && d / 0x7cc < tam && usados[d / 0x7cc] >= 0)
        {
            if (off == 0x18) achado = (void*)v;
            if (logar && n < 200) n += snprintf(b + n, sizeof(b) - n, " +0x%x=ped%ld", off, d / 0x7cc);
        }
    }
    if (logar)
    {
        long dn = nosso ? (long)((char*)nosso - objs) / 0x7cc : -1;
        n += snprintf(b + n, sizeof(b) - n, " | nosso=ped%ld", dn);
        if (achado) n += snprintf(b + n, sizeof(b) - n, " | jogo: vida=%.0f estado=%u", *(float*)((char*)achado + 0x544), *(uint32_t*)((char*)achado + 0x44c));
        Note(b);
        gLogsTarefa++; gUltLogTarefa = t;
    }
    return achado;
}
static long long gDesde56 = 0, gDesalinhado = 0;
static void* gUlt56 = NULL;
static void* AcharInimigo(void* cj, const float* fonte, const float* corpo, const float* refCam, bool usarCam, float* alvo, void* atual, bool* novo)
{
    *novo = false;
    gMotivo = "sem pedestre";
    if (!gPoolPed || !PedViva || !*gPoolPed) return NULL;
    char* pool = (char*)*gPoolPed;
    char* objs = *(char**)pool;
    int8_t* usados = *(int8_t**)(pool + 4);
    int tam = *(int*)(pool + 8);
    if (!objs || !usados || tam <= 0 || tam > 400) return NULL;
    float fl = sqrtf(corpo[0] * corpo[0] + corpo[1] * corpo[1]);
    if (fl < 0.3f) return NULL;

    {
        gFonteAlvo = "proprio";
        void* jogo = AlvoDoJogo(cj, objs, usados, tam, atual);
        if (jogo) gFonteAlvo = "tarefa";
        if (!jogo && ProcurarAlvo) { jogo = ProcurarAlvo(cj); if (jogo) gFonteAlvo = "procura"; }
        if (jogo && atual && jogo != atual && PedViva(atual) && *(uint32_t*)((char*)atual + 0x44c) != 56)
        {
            // o jogo costuma alternar entre dois pedestres: so trocamos para o que esta perdendo vida
            if (!(VidaDe(jogo) < VidaDe(atual) - 1.0f)) jogo = atual;
        }
        if (jogo && jogo != cj && PedViva(jogo) && *(uint32_t*)((char*)jogo + 0x44c) != 56)
        {
            char* mj = *(char**)((char*)jogo + 0x14);
            if (mj)
            {
                const float* pj = (const float*)(mj + 0x30);
                float dx = pj[0] - fonte[0], dy = pj[1] - fonte[1], dz = pj[2] - fonte[2];
                if (sqrtf(dx * dx + dy * dy) <= 4.5f && fabsf(dz) <= 3.0f)
                {
                    alvo[0] = pj[0]; alvo[1] = pj[1]; alvo[2] = pj[2] + 0.2f;
                    if (jogo != atual) *novo = true;
                    gDesalinhado = 0;
                    return jogo;
                }
            }
        }
    }
    if (atual)
    {
        long off = (char*)atual - objs;
        bool valido = off >= 0 && off % 0x7cc == 0 && off / 0x7cc < tam && usados[off / 0x7cc] >= 0;
        bool viva = valido && PedViva(atual);
        bool caido = false;
        if (viva)
        {
            uint32_t est = *(uint32_t*)((char*)atual + 0x44c);
            long long t = Agora();
            if (est == 56)
            {
                if (gUlt56 != atual) { gUlt56 = atual; gDesde56 = t; }
                caido = (t - gDesde56 > 1200);
            }
            else gUlt56 = NULL;
        }
        bool corpoOutro = false;
        if (viva && !caido)
        {
            char* mA = *(char**)((char*)atual + 0x14);
            if (mA)
            {
                const float* pA = (const float*)(mA + 0x30);
                float ax = pA[0] - fonte[0], ay = pA[1] - fonte[1], ad = sqrtf(ax * ax + ay * ay);
                if (ad > 0.05f)
                {
                    float cb = (ax * corpo[0] + ay * corpo[1]) / (ad * fl);   // 1 = o corpo encara o alvo
                    long long t = Agora();
                    if (cb < 0.26f) { if (gDesalinhado == 0) gDesalinhado = t; corpoOutro = (t - gDesalinhado > 350); }
                    else gDesalinhado = 0;
                }
            }
        }
        if (corpoOutro) gMotivo = "corpo encara outro";
        if (!valido) gMotivo = "alvo saiu da lista";
        else if (!viva) gMotivo = "alvo morreu";
        else if (caido) gMotivo = "alvo caido";
        if (viva && !caido && !corpoOutro)
        {
            char* m = *(char**)((char*)atual + 0x14);
            if (m)
            {
                const float* pos = (const float*)(m + 0x30);
                float dx = pos[0] - fonte[0], dy = pos[1] - fonte[1], dz = pos[2] - fonte[2];
                if (sqrtf(dx * dx + dy * dy) <= 4.2f && fabsf(dz) <= 3.0f)
                {
                    alvo[0] = pos[0]; alvo[1] = pos[1]; alvo[2] = pos[2] + 0.2f;
                    return atual;
                }
                gMotivo = "alvo longe";
            }
        }
    }
    void* melhor = NULL;
    float melhorNota = 1e9f;
    float limiar = (gMotivo[0] == 'c') ? 0.2f : -0.5f;   // depois de perder o alvo por causa do corpo, so quem o corpo encara
    for (int i = 0; i < tam; i++)
    {
        if (usados[i] < 0) continue;
        char* p = objs + (size_t)i * 0x7cc;
        if (p == (char*)cj || !PedViva(p) || *(uint32_t*)(p + 0x44c) == 56) continue;
        char* m = *(char**)(p + 0x14);
        if (!m) continue;
        const float* pos = (const float*)(m + 0x30);
        float dx = pos[0] - fonte[0], dy = pos[1] - fonte[1], dz = pos[2] - fonte[2];
        float d = sqrtf(dx * dx + dy * dy);
        if (d > 3.6f || d < 0.05f || fabsf(dz) > 3.0f) continue;
        float al = (dx * corpo[0] + dy * corpo[1]) / (d * fl);       // 1 = bem na frente do corpo
        if (usarCam)
        {
            float alc = (dx * refCam[0] + dy * refCam[1]) / d;       // 1 = bem na frente da camera
            if (alc > al) al = alc;
        }
        if (al < limiar) continue;
        float nota = d * (2.0f - al) + VidaDe(p) * 0.08f;
        if (nota < melhorNota) { melhorNota = nota; melhor = p; alvo[0] = pos[0]; alvo[1] = pos[1]; alvo[2] = pos[2] + 0.2f; }
    }
    if (melhor) { *novo = true; gDesalinhado = 0; }
    else if (!atual || gMotivo[0] == 's' || gMotivo[0] == 'c') gMotivo = "nenhum inimigo vivo na frente";
    return melhor;
}

// Direcao que NOS mantemos durante a luta. O jogo refaz a direcao natural da camera a cada quadro, entao
// partir dela sempre da so um pedaco do caminho: guardamos a nossa e a aproximamos do alvo a cada quadro.
static float gDir[3] = { 0, 1, 0 };
static bool gDirAtiva = false, gSaindo = false;
static void LutaPasso(void* cam);

static void AplicarDirecao(void* cam, const float* d)
{
    float* c = (float*)((char*)cam + 0x168);
    float* cima = (float*)((char*)cam + 0x18c);
    float nl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (nl < 0.1f) return;
    float nx = d[0] / nl, ny = d[1] / nl, nz = d[2] / nl;
    float hl = nx * nx + ny * ny;
    if (hl < 0.01f) return;
    c[0] = nx; c[1] = ny; c[2] = nz;
    float ul = sqrtf(nz * nz * hl + hl * hl);
    if (ul > 0.001f) { cima[0] = -nx * nz / ul; cima[1] = -ny * nz / ul; cima[2] = hl / ul; }
}

static void HookOf_CCamProcess(void* cam)
{
    CCamProcess_orig(cam);
    unsigned at = (uint8_t)Camera[0x57];
    if (at > 2 || (char*)cam != Camera + 0x170 + at * 0x210) return;
    DesenharTracadores();
    bool estavaTravada = gLutaTrava;
    LutaPasso(cam);
    if (gTocando) gSaindo = false;                         // o jogador pegou a camera: nada de suavizar
    if (estavaTravada && !gLutaTrava && !gTocando) gSaindo = true;
    if (!gLutaTrava)
    {
        gDirAtiva = false;
        if (gSaindo)
        {
            // volta da nossa direcao para a natural aos poucos, em vez de dar um tranco
            float* c = (float*)((char*)cam + 0x168);
            float cl = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
            if (cl > 0.1f)
            {
                float nat[3] = { c[0] / cl, c[1] / cl, c[2] / cl };
                float dot = nat[0] * gDir[0] + nat[1] * gDir[1] + nat[2] * gDir[2];
                if (dot > 0.998f) gSaindo = false;
                else
                {
                    for (int i = 0; i < 3; i++) gDir[i] += (nat[i] - gDir[i]) * 0.2f;
                    AplicarDirecao(cam, gDir);
                }
            }
        }
    }
}

static void LutaPasso(void* cam)
{
    if (!gPoolPed || !PedViva || !GetPad) return;
    if (*(uint16_t*)((char*)cam + 0x0e) != 8) { gLutaTrava = false; return; }
    void* ped = FindPlayerPed(-1);
    if (!ped || FindPlayerVehicle(-1, false)) { gLutaTrava = false; return; }
    int a = ArmaNaMao(ped);
    if (a < 0 || a > 15) { gLutaTrava = false; return; }
    void* pad = GetPad(0);
    long long agora = Agora();
    bool golpe = false;
    if (pad && PadMeleeJust && PadMeleeJust(pad)) golpe = true;
    if (pad && PadMeleeHeld && PadMeleeHeld(pad)) golpe = true;
    if (golpe) gLutaAte = agora + 2500;
    static long long tocouEm = 0;
    if (gTocando) tocouEm = agora;
    bool usarCam = (tocouEm != 0 && agora - tocouEm < 2000);
    // enquanto o dedo arrasta (e 0,7 s depois) a camera e do jogador; depois volta a seguir se ainda ha luta
    if (gTocando || agora - tocouEm < 700)
    {
        if (gLutaTrava && gLutaCam < 100) { gLutaCam++; Note("v85: luta: jogador mexeu a camera, solta"); }
        gLutaTrava = false; gLutaAlvo = NULL;
        return;
    }
    if (agora > gLutaAte) { if (gLutaTrava && gLutaCam < 100) { gLutaCam++; Note("v85: luta: fim da luta, solta"); } gLutaTrava = false; gLutaAlvo = NULL; return; }

    char* m = *(char**)((char*)ped + 0x14);
    if (!m) return;
    const float* corpo = (const float*)(m + 0x10);
    float* c = (float*)((char*)cam + 0x168);
    float* fonte = (float*)((char*)cam + 0x174);
    float* cima = (float*)((char*)cam + 0x18c);
    float alvo[3];
    bool novo = false;
    float rc = sqrtf(c[0] * c[0] + c[1] * c[1]);
    float refCam[2] = { rc > 0.1f ? c[0] / rc : corpo[0], rc > 0.1f ? c[1] / rc : corpo[1] };
    void* inimigo = AcharInimigo(ped, fonte, corpo, refCam, usarCam, alvo, gLutaTrava ? gLutaAlvo : NULL, &novo);
    if (!inimigo)
    {
        // mantem o motivo para o log abaixo
        if (gLutaTrava && gLutaCam < 100)
        {
            gLutaCam++;
            char b[120]; snprintf(b, sizeof(b), "v85: luta: solta (%s)", gMotivo);
            Note(b);
        }
        gLutaTrava = false; gLutaAlvo = NULL;
        return;
    }
    float dx = alvo[0] - fonte[0], dy = alvo[1] - fonte[1], dz = alvo[2] - fonte[2];
    float dl = sqrtf(dx * dx + dy * dy + dz * dz);
    if (dl < 0.1f) return;
    float tx = dx / dl, ty = dy / dl, tz = dz / dl;
    if (tz < -0.9f) tz = -0.9f;
    if (tz > 0.5f) tz = 0.5f;
    if (!gLutaTrava || inimigo != gLutaAlvo)
    {
        if (gLutaCam < 100)
        {
            gLutaCam++;
            char b[220];
            snprintf(b, sizeof(b), "v85: luta: alvo novo fonte=%s dist=%.1f vida=%.0f estado=%u camera=(%.2f %.2f %.2f) alvo=(%.2f %.2f %.2f) arma=%d",
                     gFonteAlvo, dl, VidaDe(inimigo), *(uint32_t*)((char*)inimigo + 0x44c), c[0], c[1], c[2], tx, ty, tz, a);
            Note(b);
        }
        gLutaAlvo = inimigo;
    }
    {   // so para aprender: estado e vida do alvo durante a luta (para reconhecer "derrubado")
        static int ult = 0, quantos = 0;
        uint32_t est = *(uint32_t*)((char*)inimigo + 0x44c);
        if ((int)est != ult && quantos < 60)
        {
            quantos++; ult = (int)est;
            char b[120];
            snprintf(b, sizeof(b), "v85: alvo estado=%u vida=%.0f", est, VidaDe(inimigo));
            Note(b);
        }
    }
    gLutaTrava = true;
    // aproxima a NOSSA direcao do alvo aos poucos (evita tranco) e deixa a camera sempre em pe
    if (!gDirAtiva)
    {
        float cl0 = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
        if (cl0 < 0.1f) return;
        gDir[0] = c[0] / cl0; gDir[1] = c[1] / cl0; gDir[2] = c[2] / cl0;
        gDirAtiva = true; gSaindo = false;
    }
    for (int i = 0; i < 3; i++) { float t3[3] = { tx, ty, tz }; gDir[i] += (t3[i] - gDir[i]) * 0.25f; }
    AplicarDirecao(cam, gDir);
    (void)cima;
}

// Enquanto mira, pedimos a camera da luneta (modo 7) do mesmo jeito que o script pede a dele.
static void VerLuneta(void* ped)
{
    UnificarGrupos();
    // (v64) SeguirLuta(ped) desligado: o ajuste agora e feito dentro do calculo da camera
    VerLuta(ped);
    if (PegaSkill && PegaInfo && gLogsSkill < 40)
    {
        int a = ArmaNaMao(ped);
        if (a >= 22 && a <= 38)
        {
            int sk = PegaSkill(ped, a);
            uint32_t* w = (uint32_t*)PegaInfo(a, (signed char)sk);
            char t[100];
            snprintf(t, sizeof(t), "v85: arma=%d habilidade=%d grupo=%u", a, sk, w ? (unsigned)w[7] : 999u);
            if (strcmp(t, gSkillAntes) != 0) { strcpy(gSkillAntes, t); gLogsSkill++; Note(t); }
        }
    }
    if (!Devolver) return;
    int arma = ArmaNaMao(ped);
    void* pad = GetPad(0);
    VerEstado(ped, arma);

    if (!gLuneta)
    {
        gModoLuneta = (arma == 43) ? 46 : 7;
        if ((arma == ARMA_RIFLE || arma == 43) && PedindoLuneta() && CameraDoScript(ped))
        {
            gLuneta = true;
            gArmaLuneta = arma;
            gSemPedido = 0;
            TakeControl_orig(Camera, ped, gModoLuneta, 2, 1);
            *(float*)(Camera + 0xc30) = 0;     // encerra o campo de visao do script
            Camera[0xc3d] = 0;
            NotaLuneta("luneta: entrou");
        }
        return;
    }

    gSemPedido = PedindoLuneta() ? 0 : gSemPedido + 1;
    bool soltou = pad && SairDaMira(pad);
    if (arma != gArmaLuneta || soltou || gSemPedido > 5)
    {
        gLuneta = false;
        SoltarAlvo(ped);
        LimparModo(Camera);
        TakeControl_orig(Camera, ped, 8, 2, 1);
        char b[80];
        snprintf(b, sizeof(b), "luneta: saiu (botao=%d semPedido=%d arma=%d)", soltou, gSemPedido, arma);
        NotaLuneta(b);
    }
}

static void HookOf_TakeControl(void* cam, void* alvo, short modo, short troca, int quem)
{
    if (gLuneta && modo == 8 && alvo == FindPlayerPed(-1)) return;
    TakeControl_orig(cam, alvo, modo, troca, quem);
}

static void HookOf_LerpFOV(void* cam, float de, float ate, float tempo, bool fica)
{
    if (gLuneta) return;
    LerpFOV_orig(cam, de, ate, tempo, fica);
}

// com o rifle na mao e sem mirar, o jogo desenhava o quadro da luneta no meio da tela
static void HookOf_Mira()
{
    void* cj = FindPlayerPed(-1);
    if (cj && !gLuneta && CameraDoScript(cj) && ArmaNaMao(cj) == ARMA_RIFLE) return;
    Mira_orig();
}

static void AtivarLuneta(void* h, uintptr_t lib)
{
    struct { uintptr_t entrada; const char* nome; void* novo; void** antigo; } t[] = {
        { 0x66ef34, "_ZN7CCamera11TakeControlEP7CEntityssi", (void*)&HookOf_TakeControl, (void**)&TakeControl_orig },
        { 0x670a50, "_ZN7CCamera7LerpFOVEfffb",              (void*)&HookOf_LerpFOV,     (void**)&LerpFOV_orig },
        { 0x672880, "_ZN4CHud14DrawCrossHairsEv",            (void*)&HookOf_Mira,        (void**)&Mira_orig },
    };
    Devolver_t devolver = (Devolver_t)aml->GetSym(h, "_ZN7CCamera18RestoreWithJumpCutEv");
    for (int i = 0; i < 3; i++)      // confere tudo antes de trocar qualquer entrada
    {
        uintptr_t alvo = (uintptr_t)aml->GetSym(h, t[i].nome);
        if (!devolver || !alvo || *(uintptr_t*)(lib + t[i].entrada) != alvo)
        {
            char b[100];
            snprintf(b, sizeof(b), "v85: luneta NAO ativada (item %d)", i);
            Note(b);
            return;
        }
    }
    for (int i = 0; i < 3; i++)
    {
        uintptr_t* slot = (uintptr_t*)(lib + t[i].entrada);
        *t[i].antigo = (void*)*slot;
        aml->Unprot((uintptr_t)slot, sizeof(uintptr_t));
        *slot = (uintptr_t)t[i].novo;
    }
    SairDaMira = (SairMira_t)aml->GetSym(h, "_ZN4CPad16GetExitTargetingEv");
    SoltarAlvo = (Metodo_t)aml->GetSym(h, "_ZN10CPlayerPed17ClearWeaponTargetEv");
    LimparModo = (Metodo_t)aml->GetSym(h, "_ZN7CCamera21ClearPlayerWeaponModeEv");
    if (!SairDaMira || !SoltarAlvo || !LimparModo) { Note("v85: luneta sem funcao de saida"); return; }
    Devolver = devolver;
    Note("v85: luneta OK");
}

static bool PularSeApertou(void* tarefa, void* ped)
{
    void* pad = (ped == FindPlayerPed(-1)) ? GetPad(0) : NULL;
    if (!pad || !JumpJustDown(pad)) return ProcessPed_orig(tarefa, ped);

    // mesmos enderecos que o script le: camera ativa e modo de cada uma (versao 2.00)
    unsigned ativa = *(uint8_t*)(gBaseLib + 0x951FFF);
    uint16_t* modo = ativa < 3 ? (uint16_t*)(gBaseLib + 0x952126 + ativa * 0x210) : NULL;
    if (gLogsPulo < 20)
    {
        gLogsPulo++;
        char b[96];
        snprintf(b, sizeof(b), "pulo apertado: camera=%u modo=%d", ativa, modo ? *modo : -1);
        Note(b);
    }
    if (!modo || *modo != 8) return ProcessPed_orig(tarefa, ped);

    *modo = 4;
    bool r = ProcessPed_orig(tarefa, ped);
    if (*modo == 4) *modo = 8;     // so devolve se o jogo nao trocou de camera
    return r;
}

static bool HookOf_ProcessPed(void* tarefa, void* ped)
{
    bool r = PularSeApertou(tarefa, ped);
    if (ped == FindPlayerPed(-1)) VerLuneta(ped);
    return r;
}

// procura nas tabelas da libGTASA as entradas que apontam para a funcao e troca
static int TrocarEntradas(uintptr_t alvo, uintptr_t novo)
{
    FILE* f = fopen("/proc/self/maps", "r");
    if (!f) return 0;
    static uintptr_t ini[16], fim[16];
    int n = 0;
    char linha[600];
    while (n < 16 && fgets(linha, sizeof(linha), f))
    {
        unsigned long a, b;
        char perm[8];
        if (!strstr(linha, "libGTASA.so")) continue;
        if (sscanf(linha, "%lx-%lx %7s", &a, &b, perm) != 3) continue;
        if (perm[0] != 'r' || perm[2] == 'x') continue;   // so areas de dados
        ini[n] = a; fim[n] = b; n++;
    }
    fclose(f);

    int trocas = 0;
    for (int i = 0; i < n; i++)
        for (uintptr_t* p = (uintptr_t*)ini[i]; p + 1 <= (uintptr_t*)fim[i]; p++)
        {
            if (*p != alvo) continue;
            aml->Unprot((uintptr_t)p, sizeof(uintptr_t));
            *p = novo;
            trocas++;
        }
    return trocas;
}

static void AtivarPulo(void* h, uintptr_t lib)
{
    gBaseLib = lib;
    GetPad = (GetPad_t)aml->GetSym(h, "_ZN4CPad6GetPadEi");
    JumpJustDown = (JumpJustDown_t)aml->GetSym(h, "_ZN4CPad12JumpJustDownEv");
    uintptr_t alvo = (uintptr_t)aml->GetSym(h, "_ZN23CTaskSimplePlayerOnFoot10ProcessPedEP4CPed");
    if (!GetPad || !JumpJustDown || !alvo)
    {
        char b[120];
        snprintf(b, sizeof(b), "v85: pulo NAO ativado (pad=%d pulo=%d tarefa=%d)",
                 GetPad != NULL, JumpJustDown != NULL, alvo != 0);
        Note(b);
        return;
    }
    ProcessPed_orig = (ProcessPed_t)alvo;
    int n = TrocarEntradas(alvo, (uintptr_t)&HookOf_ProcessPed);
    char b[80];
    snprintf(b, sizeof(b), n ? "v85: pulo OK (%d entradas)" : "v85: pulo NAO ativado (%d entradas)", n);
    Note(b);
}

// ---- tiro de dentro dos veiculos em primeira pessoa ----
// Fora das motos o jogo so atira se a camera estiver "olhando" para um lado. A camera
// presa do script nunca marca isso, entao marcamos so durante a funcao de tiro.
typedef void (*DriveBy_t)(void*);
typedef bool (*Olhar_t)(void*, bool);
static DriveBy_t DriveBy_orig;
static Olhar_t OlhaEsq, OlhaDir;
static int gLogsTiro = 0, gUltimoBotao = -1;

static void HookOf_DriveBy(void* veh)
{
    void* pad = GetPad(0);
    if (!pad || veh != FindPlayerVehicle(-1, false) || time(NULL) - gCamPresa > 1)
    {
        DriveBy_orig(veh);
        return;
    }
    // TheCamera: +0x57 camera ativa, cada uma com 0x210 bytes (libGTASA 2.00)
    unsigned ativa = (uint8_t)Camera[0x57];
    if (ativa > 2) { DriveBy_orig(veh); return; }
    char* cam = Camera + ativa * 0x210;
    uint8_t* esq = (uint8_t*)(cam + 0x178);
    uint8_t* dir = (uint8_t*)(cam + 0x179);
    bool e = OlhaEsq(pad, true), d = OlhaDir(pad, true);

    if ((e * 2 + d) != gUltimoBotao && gLogsTiro < 60)
    {
        gUltimoBotao = e * 2 + d; gLogsTiro++;
        char b[120];
        snprintf(b, sizeof(b), "tiro: modelo=%d esq=%d dir=%d modo=%d",
                 *(uint16_t*)((char*)veh + 0x26), e, d, *(uint16_t*)(cam + 0x17e));
        Note(b);
    }

    uint8_t antesE = *esq, antesD = *dir;
    *esq = e; *dir = d;
    DriveBy_orig(veh);
    *esq = antesE; *dir = antesD;
}

static void AtivarTiro(void* h, uintptr_t lib)
{
    OlhaEsq = (Olhar_t)aml->GetSym(h, "_ZN4CPad11GetLookLeftEb");
    OlhaDir = (Olhar_t)aml->GetSym(h, "_ZN4CPad12GetLookRightEb");
    // entrada por onde carros, motos e barcos chamam o tiro (conferida na libGTASA)
    uintptr_t* slot = (uintptr_t*)(lib + 0x674b30);
    if (!GetPad || !OlhaEsq || !OlhaDir || *slot != lib + 0x5e2659)
    {
        Note("v85: tiro NAO ativado (funcao ausente ou entrada diferente)");
        return;
    }
    DriveBy_orig = (DriveBy_t)*slot;
    aml->Unprot((uintptr_t)slot, sizeof(uintptr_t));
    *slot = (uintptr_t)&HookOf_DriveBy;
    Note("v85: tiro dos veiculos OK");
}

// v45: tiro na mira, a pe, em 1a pessoa.
// O tiro usa o mesmo caminho da 3a pessoa: o jogo pede a linha da
// camera e, so durante o tiro do jogador, recebe a linha do centro da tela.
// (na v44 o comeco dessa linha ficava sem valor: o impacto em pneu e vidro falhava)
struct Vet { float x, y, z; };
typedef bool (*Atirar_t)(void*, void*, Vet*, Vet*, void*, Vet*, Vet*, bool, bool);
typedef bool (*Linha_t)(void*, float, float, float, float, Vet*, Vet*);
static Atirar_t Atirar_orig;
static Linha_t Linha_orig;
static bool gTiroNaMira = false;   // ligado so durante o tiro do jogador
static bool gUsouLinha = false;
static int gLogsMira = 0;

// armas de bala: pistolas, escopetas, submetralhadoras, fuzis, rifle sem luneta e minigun
static bool ArmaDeBala(int arma) { return (arma >= 22 && arma <= 33) || arma == 38; }

// camera ativa (TheCamera +0x170, 0x210 cada): +0x0e modo, +0x168 frente, +0x174 posicao
static char* CamAtiva()
{
    unsigned ativa = (uint8_t)Camera[0x57];
    return ativa < 3 ? Camera + 0x170 + ativa * 0x210 : NULL;
}

static bool HookOf_Linha(void* camera, float alcance, float x, float y, float z, Vet* ini, Vet* fim)
{
    char* cam = gTiroNaMira ? CamAtiva() : NULL;
    if (!cam) return Linha_orig(camera, alcance, x, y, z, ini, fim);
    Vet frente = *(Vet*)(cam + 0x168);
    Vet olho = *(Vet*)(cam + 0x174);
    float tam = frente.x * frente.x + frente.y * frente.y + frente.z * frente.z;
    if (!(tam > 0.9f && tam < 1.1f)) return Linha_orig(camera, alcance, x, y, z, ini, fim);

    // comeco: ponto da linha da mira ao lado da arma; fim: longe na mesma linha
    float d = (x - olho.x) * frente.x + (y - olho.y) * frente.y + (z - olho.z) * frente.z;
    if (d < 0.0f) d = 0.0f;
    if (d > 2.0f) d = 2.0f;
    Vet comeco = { olho.x + frente.x * d, olho.y + frente.y * d, olho.z + frente.z * d };
    *ini = comeco;
    fim->x = comeco.x + frente.x * alcance;
    fim->y = comeco.y + frente.y * alcance;
    fim->z = comeco.z + frente.z * alcance;
    gUsouLinha = true;
    return true;
}

static bool HookOf_Atirar(void* arma, void* quem, Vet* origem, Vet* cano, void* alvoEnt,
                          Vet* alvoPos, Vet* origemAlt, bool a, bool b)
{
    void* cj = FindPlayerPed(-1);
    int tipo = *(int*)arma;
    char* cam = CamAtiva();
    if (!cj || quem != cj || !cam || !ArmaDeBala(tipo) || FindPlayerVehicle(-1, false)
        || !CameraDoScript(cj) || *(uint16_t*)(cam + 0x0e) != 8)
        return Atirar_orig(arma, quem, origem, cano, alvoEnt, alvoPos, origemAlt, a, b);

    // so durante este tiro o jogo ve o modo de mira (53); depois volta como estava
    uint16_t* modo = (uint16_t*)(cam + 0x0e);
    uint16_t antes = *modo;
    *modo = 0x35;
    gTiroNaMira = true;
    gUsouLinha = false;
    bool r = Atirar_orig(arma, quem, origem, cano, NULL, NULL, origemAlt, a, b);
    gTiroNaMira = false;
    *modo = antes;

    if (gLogsMira < 30)
    {
        gLogsMira++;
        Vet frente = *(Vet*)(cam + 0x168);
        char t[120];
        snprintf(t, sizeof(t), "v85: tiro arma=%d linha=%s frente=%.2f %.2f %.2f",
                 tipo, gUsouLinha ? "mira" : "NAO", frente.x, frente.y, frente.z);
        Note(t);
    }
    return r;
}

static void AtivarMira(void* h, uintptr_t lib)
{
    struct { uintptr_t entrada; const char* nome; void* novo; void** antigo; } t[] = {
        { 0x67568c, "_ZN7CCamera28Find3rdPersonCamTargetVectorEf7CVectorRS0_S1_",
          (void*)&HookOf_Linha, (void**)&Linha_orig },
        { 0x6716d0, "_ZN7CWeapon14FireInstantHitEP7CEntityP7CVectorS3_S1_S3_S3_bb",
          (void*)&HookOf_Atirar, (void**)&Atirar_orig },
    };
    for (int i = 0; i < 2; i++)      // confere tudo antes de trocar qualquer entrada
    {
        uintptr_t alvo = (uintptr_t)aml->GetSym(h, t[i].nome);
        if (!alvo || *(uintptr_t*)(lib + t[i].entrada) != alvo)
        {
            char m[100];
            snprintf(m, sizeof(m), "v85: tiro na mira NAO ativado (item %d)", i);
            Note(m);
            return;
        }
    }
    for (int i = 0; i < 2; i++)
    {
        uintptr_t* slot = (uintptr_t*)(lib + t[i].entrada);
        *t[i].antigo = (void*)*slot;
        aml->Unprot((uintptr_t)slot, sizeof(uintptr_t));
        *slot = (uintptr_t)t[i].novo;
    }
    Note("v85: tiro na mira OK");
}

// v47: corpo do CJ acompanha a camera (para cima e para baixo) ao mirar em 1a pessoa.
// Na maioria das armas o jogo inclina o corpo por um valor guardado (dados do jogador +0x54,
// negativo = para cima) que so a camera da 3a pessoa atualiza; em 1a pessoa ficava o valor velho.
// Armas de "mirar com o braco" (arma +0x18 bit 1) usam outro caminho: o da mira da 3a pessoa,
// com a linha do centro da tela.
// Com alvo travado (tocar num NPC) nada muda: o jogo ja se curva sozinho.
typedef uintptr_t (*MirarCorpo_t)(void*, void*);
static MirarCorpo_t MirarCorpo_orig;
static int gLogsCorpo = 0;
static int gArmaCorpo = -1;
static float gInclinaCorpo = 99.0f;

// armas que o CJ aponta: as de bala, lanca-foguetes, lanca-chamas, spray e extintor
static bool ArmaQueAponta(int arma) { return (arma >= 22 && arma <= 38 && arma != 34) || arma == 41 || arma == 42; }

static uintptr_t HookOf_MirarCorpo(void* tarefa, void* ped)
{
    void* cj = FindPlayerPed(-1);
    char* cam = CamAtiva();
    char* dados = (cj && ped == cj) ? *(char**)((char*)ped + 0x444) : NULL;
    char* info = *(char**)((char*)tarefa + 0x30);
    if (!dados || !cam || !info || *(void**)((char*)tarefa + 0x1c) != NULL    // alvo travado
        || !ArmaQueAponta(ArmaNaMao(ped)) || FindPlayerVehicle(-1, false)
        || !CameraDoScript(ped) || *(uint16_t*)(cam + 0x0e) != 8)
        return MirarCorpo_orig(tarefa, ped);

    float z = ((Vet*)(cam + 0x168))->z;      // altura para onde a camera olha
    if (!(z >= -1.0f && z <= 1.0f)) return MirarCorpo_orig(tarefa, ped);
    float* guardada = (float*)(dados + 0x54);
    float antiga = *guardada;
    float nova = -asinf(z);
    *guardada = nova;

    bool braco = (info[0x18] & 2) != 0;
    uintptr_t r;
    if (braco)
    {
        // +0x34 bit 3: mira livre (o jogo exige para apontar o braco)
        uint8_t* livre = (uint8_t*)(dados + 0x34);
        bool tinha = (*livre & 8) != 0;
        uint16_t* modo = (uint16_t*)(cam + 0x0e);
        uint16_t antes = *modo;
        *livre |= 8;
        *modo = 0x35;
        gTiroNaMira = true;
        r = MirarCorpo_orig(tarefa, ped);
        gTiroNaMira = false;
        *modo = antes;
        if (!tinha) *livre &= ~8;
    }
    else r = MirarCorpo_orig(tarefa, ped);

    int arma = ArmaNaMao(ped);
    if (gLogsCorpo < 40 && (arma != gArmaCorpo || fabsf(nova - gInclinaCorpo) > 0.3f))
    {
        gArmaCorpo = arma;
        gInclinaCorpo = nova;
        gLogsCorpo++;
        char t[120];
        snprintf(t, sizeof(t), "v85: corpo arma=%d braco=%d inclinacao antiga=%.2f nova=%.2f",
                 arma, braco ? 1 : 0, antiga, nova);
        Note(t);
    }
    return r;
}

static void AtivarCorpo(void* h, uintptr_t lib)
{
    uintptr_t* slot = (uintptr_t*)(lib + 0x6730a0);
    uintptr_t alvo = (uintptr_t)aml->GetSym(h, "_ZN17CTaskSimpleUseGun6AimGunEP4CPed");
    if (!Linha_orig || !alvo || *slot != alvo)
    {
        Note("v85: corpo na mira NAO ativado");
        return;
    }
    MirarCorpo_orig = (MirarCorpo_t)*slot;
    aml->Unprot((uintptr_t)slot, sizeof(uintptr_t));
    *slot = (uintptr_t)&HookOf_MirarCorpo;
    Note("v85: corpo na mira OK");
}

extern "C" void OnModLoad()
{
    logger->SetTag("FPS Teste");
    uintptr_t lib = aml->GetLib("libGTASA.so");
    void* h = aml->GetLibHandle("libGTASA.so");
    if (!lib || !h) { Note("v85: libGTASA nao encontrada"); return; }

    FindPlayerPed     = (FindPlayerPed_t)aml->GetSym(h, "_Z13FindPlayerPedi");
    FindPlayerVehicle = (FindPlayerVehicle_t)aml->GetSym(h, "_Z17FindPlayerVehicleib");
    GetHier  = (GetHier_t)aml->GetSym(h, "_Z29GetAnimHierarchyFromSkinClumpP7RpClump");
    GetIndex = (GetIndex_t)aml->GetSym(h, "_Z17RpHAnimIDGetIndexP16RpHAnimHierarchyi");
    Camera   = (char*)aml->GetSym(h, "TheCamera");

    // posicao de CPed::Render na tabela do jogador (conferida no log da v13)
    uintptr_t* slot = (uintptr_t*)(lib + 0x6692d4);
    if (!FindPlayerPed || !FindPlayerVehicle || !GetHier || !GetIndex || !Camera
        || *slot != lib + 0x4a68f5)
    {
        Note("v85: NAO ativado (funcao ausente ou tabela diferente)");
        aml->ShowToast(true, "FPS Teste v85: NAO ativado");
        return;
    }
    Render_orig = (Render_t)*slot;
    aml->Unprot((uintptr_t)slot, sizeof(uintptr_t));
    *slot = (uintptr_t)&HookOf_Render;
    Note("v85:carregado: gancho OK");

    gPoolPed     = (void**)aml->GetSym(h, "_ZN6CPools11ms_pPedPoolE");
    PedViva      = (PedViva_t)aml->GetSym(h, "_ZNK4CPed7IsAliveEv");
    TarefaLuta   = (TarefaLuta_t)aml->GetSym(h, "_ZNK16CPedIntelligence15GetTaskFightingEv");
    ProcurarAlvo = (TarefaLuta_t)aml->GetSym(h, "_ZN10CPlayerPed15FindPedToAttackEv");
    Note(TarefaLuta ? "v85: tarefa de luta OK" : "v85: tarefa de luta indisponivel (usa so o corpo)");
    Note(ProcurarAlvo ? "v85: procura de alvo do jogo OK" : "v85: procura de alvo do jogo indisponivel");
    PadMeleeHeld = (PadBotao_t)aml->GetSym(h, "_ZN4CPad14GetMeleeAttackEv");
    PadMeleeJust = (PadBotao_t)aml->GetSym(h, "_ZN4CPad19MeleeAttackJustDownEv");
    if (!GetPad) GetPad = (GetPad_t)aml->GetSym(h, "_ZN4CPad6GetPadEi");
    Note((gPoolPed && PedViva && PadMeleeHeld && PadMeleeJust && GetPad) ? "v85: luta: inimigos e botao OK" : "v85: luta: funcao ausente (camera de luta desligada)");
    GetStat = (GetStat_t)aml->GetSym(h, "_ZN6CStats12GetStatValueEt");
    if (!GetStat) GetStat = (GetStat_t)aml->GetSym(h, "_ZN6CStats12GetStatValueE6eStats");
    Note(GetStat ? "v85: gordura e musculo OK" : "v85: gordura e musculo indisponiveis");

    {
        uintptr_t* slotCC = (uintptr_t*)(lib + 0x6703f0);
        if (*slotCC == lib + 0x3bf2b1)
        {
            CCamProcess_orig = (CCamProcess_t)*slotCC;
            aml->Unprot((uintptr_t)slotCC, sizeof(uintptr_t));
            *slotCC = (uintptr_t)&HookOf_CCamProcess;
            Note("v85: camera de luta OK");
        }
        else Note("v85: camera de luta NAO ativada (entrada diferente)");
    }
    uintptr_t* slotProc = (uintptr_t*)(lib + 0x675614);
    if (*slotProc == lib + 0x3cd4d5)
    {
        CamProc_orig = (CamProc_t)*slotProc;
        aml->Unprot((uintptr_t)slotProc, sizeof(uintptr_t));
        *slotProc = (uintptr_t)&HookOf_CamProc;
        Note("v85: inclinacao do helicoptero OK");
    }
    else Note("v85: inclinacao NAO ativada (entrada diferente)");

    // entrada por onde o jogo prende a camera (conferida no log da v23)
    uintptr_t* slotCam = (uintptr_t*)(lib + 0x66ead8);
    if (*slotCam == lib + 0x3e17e9)
    {
        Attach_orig = (Attach_t)*slotCam;
        aml->Unprot((uintptr_t)slotCam, sizeof(uintptr_t));
        *slotCam = (uintptr_t)&HookOf_Attach;
        char path[512];
        snprintf(path, sizeof(path), "%s/fpsajustes.txt", aml->GetAndroidDataPath());
        LerAjustes(path);
        Note("v85: ajuste de camera OK");
        OssoPos = (OssoPos_t)aml->GetSym(h, "_ZN4CPed15GetBonePositionER5RwV3djb");
    PegaInfo = (PegaInfo_t)aml->GetSym(h, "_ZN11CWeaponInfo13GetWeaponInfoE11eWeaponTypea");
    PegaSkill = (PegaSkill_t)aml->GetSym(h, "_ZN4CPed14GetWeaponSkillE11eWeaponType");
        if (!OssoPos) Note("v85: camera de moto NAO ativada (funcao ausente)");
    }
    else Note("v85: ajuste de camera NAO ativado (entrada diferente)");
    {
        AddTraceF = (AddTraceF_t)aml->GetSym(h, "_ZN13CBulletTraces8AddTraceEP7CVectorS1_fjh");
        RegistraCorona = (Corona_t)aml->GetSym(h, "_ZN8CCoronas14RegisterCoronaEjP7CEntityhhhhRK7CVectorffhhhhhfbfbfbb");
        uintptr_t* slotFx = (uintptr_t*)(lib + 0x672088);
        if (AddTraceF && *slotFx == lib + 0x5c1da9)
        {
            aml->Unprot((uintptr_t)slotFx, sizeof(uintptr_t));
            *slotFx = (uintptr_t)&HookOf_AddTraceF;
            Note("v85: feixe comum mais visivel OK");
        }
        else Note("v85: feixe comum NAO ativado (entrada diferente)");
        uintptr_t* slotTr = (uintptr_t*)(lib + 0x6740fc);
        if (*slotTr == lib + 0x5c1b65)
        {
            AddTraceIP_orig = (AddTraceIP_t)*slotTr;
            aml->Unprot((uintptr_t)slotTr, sizeof(uintptr_t));
            *slotTr = (uintptr_t)&HookOf_AddTraceIP;
            Note(RegistraCorona ? "v85: tracador das aeronaves OK (com brilho)" : "v85: tracador das aeronaves OK (sem brilho)");
        }
        else Note("v85: tracador das aeronaves NAO ativado (entrada diferente)");
    }
    {
        RwRenderStateSetF = (RwRSS_t)aml->GetSym(h, "_Z16RwRenderStateSet13RwRenderStatePv");
        gAlphaList = (char*)aml->GetSym(h, "_ZN18CVisibilityPlugins11m_alphaListE");
        uintptr_t* slotA = (uintptr_t*)(lib + 0x670e90);
        if (RwRenderStateSetF && gAlphaList && *slotA == lib + 0x5d6cd1)
        {
            RenderAlpha_orig = (RenderAlpha_t)*slotA;
            aml->Unprot((uintptr_t)slotA, sizeof(uintptr_t));
            *slotA = (uintptr_t)&HookOf_RenderAlpha;
            Note("v85: vidro sem profundidade OK");
        }
        else Note("v85: vidro sem profundidade NAO ativado (entrada diferente)");
    }
    GetVeiculo = (GetVeiculo_t)aml->GetSym(h, "_ZN6CPools10GetVehicleEi");
    gPoolVeh = (void**)aml->GetSym(h, "_ZN6CPools15ms_pVehiclePoolE");
    {
        // o jogo so desenha os feixes quando MobileSettings::settings[+8] == 3
        char* fx = (char*)aml->GetSym(h, "_ZN14MobileSettings8settingsE");
        uintptr_t* slotSF = (uintptr_t*)(lib + 0x66f868);
        if (fx && *(int*)(fx + 8) >= 0 && *(int*)(fx + 8) <= 5 && *slotSF == lib + 0x5c0ac5)
        {
            gFxStruct = fx;
            gFxG = (char*)aml->GetSym(h, "g_fx");
            SpecialFXRender_orig = (SpecialFXRender_t)*slotSF;
            aml->Unprot((uintptr_t)slotSF, sizeof(uintptr_t));
            *slotSF = (uintptr_t)&HookOf_SpecialFXRender;
            Note("v85: feixes em qualquer qualidade OK");
        }
        else Note("v85: feixes em qualquer qualidade NAO ativado");
    }
    ParaAtomos = (ForAllAtoms_t)aml->GetSym(h, "_Z20RpClumpForAllAtomicsP7RpClumpPFP8RpAtomicS2_PvES3_");
    ParaMateriais = (ForAllMats_t)aml->GetSym(h, "_Z25RpGeometryForAllMaterialsP10RpGeometryPFP10RpMaterialS2_PvES3_");
    Note((ParaAtomos && ParaMateriais) ? "v85: vidro do barco OK" : "v85: vidro do barco indisponivel");
    AtivarPulo(h, lib);
    AtivarTiro(h, lib);
    AtivarLuneta(h, lib);
    AtivarMira(h, lib);
    AtivarCorpo(h, lib);
    Tocou = (Tocou_t)aml->GetSym(h, "_ZN15CTouchInterface9IsTouchedENS_9WidgetIDsEP9CVector2Di");
    BotaoEsq = (Botao_t)aml->GetSym(h, "_ZN4CPad11GetLookLeftEb");
    BotaoDir = (Botao_t)aml->GetSym(h, "_ZN4CPad12GetLookRightEb");
    PegarPad = (void* (*)(int))aml->GetSym(h, "_ZN4CPad6GetPadEi");
    Note(Tocou ? "v85: olhar livre OK" : "v85: olhar livre NAO ativado");
    aml->ShowToast(true, "FPS Teste v85: ativado");
}
