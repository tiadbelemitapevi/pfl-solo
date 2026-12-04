// Teste offline do núcleo do PFL Solo (sem JUCE).
// Simula o Logic: a cada ciclo de áudio, os canais (taps) e o Monitor são
// processados em ordem aleatória. Um canal com o plugin DESLIGADO simplesmente
// não é processado (é o que o Logic faz com um insert em bypass).

#include "../Source/PflCore.h"

#include <cstdio>
#include <functional>
#include <random>
#include <vector>

using namespace pfl;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FALHOU: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static float impulse (int64_t g) { return (g % 4800 == 1000) ? 1.0f : 0.0f; }

struct Tap
{
    int slot = -1;
    int channels = 1;
    std::function<bool (int)> on = [] (int) { return true; };            // plugin ligado neste ciclo?
    std::function<float (int64_t)> signal = impulse;                     // sinal na posição global
    int64_t lastCycle = -100;                                            // para detectar "acabou de ligar"
};

static int lastD = 256;

// Opções da simulação.
struct Sim
{
    int     monitorBlockMultiple = 1;   // Monitor com bloco maior que os canais
    float   program        = 0.01f;     // o que chega no aux de monitor
    int64_t tapClockOffset = 0;         // relógio dos canais deslocado do Monitor
    int     burst          = 1;         // reprodução: blocos processados em rajadas de N
    int     jumpAtCycle    = -1;        // salto de posição (locate/ciclo) neste ciclo
    int64_t jumpBy         = 0;         // ... de quantas amostras
};

static std::vector<float> run (int numCycles, int n, bool useHostTime, std::vector<Tap>& taps,
                               unsigned seed, Sim sim = {})
{
    const double sr = 48000.0;
    auto& reg = registry();
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> jitter (0.0, 1.0);

    for (auto& t : taps) t.slot = reg.claim();

    MonitorMixer mixer;
    mixer.prepare (sr);

    const int mb = sim.monitorBlockMultiple;
    std::vector<float> out ((size_t) numCycles * n, 0.0f);
    std::vector<float> bufL (n * mb), bufR (n * mb);
    std::vector<float> tapL (n), tapR (n);
    const double blockNs = n * 1.0e9 / sr;

    for (int c = 0; c < numCycles; ++c)
    {
        const int64_t g0 = (int64_t) c * n;
        const int64_t base = 5'000'000'000LL;

        // Relógio do Logic (com o salto de posição, se houver).
        const int64_t timeline = g0 + ((sim.jumpAtCycle >= 0 && c >= sim.jumpAtCycle) ? sim.jumpBy : 0);
        const int64_t clockNs  = useHostTime ? base + (int64_t) std::llround ((double) timeline * 1.0e9 / sr) : 0;
        const bool jumpNow = (c == sim.jumpAtCycle);
        const int kind = (useHostTime && ! jumpNow) ? 1 : 0;   // no bloco do salto o relógio não é confiável

        // Relógio do sistema: em rajadas (reprodução) ou bloco a bloco com atraso aleatório.
        auto wallFor = [&] (int cycle)
        {
            if (sim.burst > 1)
                return base + (int64_t) ((double) (cycle / sim.burst) * sim.burst * blockNs + (cycle % sim.burst) * 40'000.0);
            return base + (int64_t) std::llround ((double) cycle * blockNs) + (int64_t) (jitter (rng) * 0.6 * blockNs);
        };

        std::vector<int> order;
        for (int k = 0; k < (int) taps.size(); ++k) order.push_back (k);
        order.push_back (-1);
        std::shuffle (order.begin(), order.end(), rng);

        for (int who : order)
        {
            if (who >= 0)
            {
                auto& t = taps[who];
                if (! t.on (c)) continue;

                for (int i = 0; i < n; ++i) tapL[i] = tapR[i] = t.signal (g0 + i);
                const float* ptrs[2] = { tapL.data(), tapR.data() };
                const bool newRun = (c - t.lastCycle) > 4 || jumpNow;
                t.lastCycle = c;
                const int64_t tapClock = clockNs - (int64_t) std::llround ((double) sim.tapClockOffset * 1.0e9 / sr);
                writeTapBlock (reg.slots[t.slot], ptrs, t.channels, n, tapClock, kind, sr, newRun, wallFor (c));
                reg.noteBlockSize (n);
            }
            else
            {
                if (mb > 1 && (c % mb) != mb - 1)
                    continue;

                const int mn = n * mb;
                const int64_t mg0 = g0 - (int64_t) n * (mb - 1);
                const int64_t mTimeline = mg0 + ((sim.jumpAtCycle >= 0 && c >= sim.jumpAtCycle) ? sim.jumpBy : 0);
                const int64_t mClock = useHostTime ? base + (int64_t) std::llround ((double) mTimeline * 1.0e9 / sr) : 0;

                std::fill (bufL.begin(), bufL.begin() + mn, sim.program);
                std::fill (bufR.begin(), bufR.begin() + mn, sim.program);
                float* io[2] = { bufL.data(), bufR.data() };
                mixer.process (io, 2, mn, mClock, kind, wallFor (c - (mb - 1)), 1.0f, 0.0f);
                lastD = mixer.delayFrames();

                for (int i = 0; i < mn; ++i)
                    out[(size_t) (mg0 + i)] = bufL[i];
            }
        }
    }

    return out;
}

static void resetRegistry()
{
    auto& reg = registry();
    for (int i = 0; i < kMaxSlots; ++i)
        reg.release (i);
    reg.maxBlock.store (128);
}

static void peaksIn (const std::vector<float>& v, int64_t from, int64_t to,
                     std::vector<int64_t>& pos, std::vector<float>& amp)
{
    for (int64_t i = from; i < to && i < (int64_t) v.size(); ++i)
        if (v[(size_t) i] > 0.5f) { pos.push_back (i); amp.push_back (v[(size_t) i]); }
}

int main()
{
    const int n = 128;

    // 1) Canais 0, 2, 4 ligados; 1 e 3 desligados desde o início.
    //    Esperado: impulsos dos três somados (=3) e alinhados, latência D, programa mudo.
    for (unsigned seed = 1; seed <= 20; ++seed)
    {
        resetRegistry();
        std::vector<Tap> taps (5);
        for (int k = 0; k < 5; ++k)
        {
            taps[k].channels = (k % 2) ? 2 : 1;
            if (k == 1 || k == 3) taps[k].on = [] (int) { return false; };
        }

        auto out = run (1500, n, true, taps, seed);
        const int D = lastD;

        std::vector<int64_t> pos; std::vector<float> amp;
        peaksIn (out, 100 * n, 1500 * n, pos, amp);
        CHECK (! pos.empty(), "seed %u: nenhum impulso", seed);
        for (size_t i = 0; i < pos.size(); ++i)
        {
            CHECK (std::abs (amp[i] - 3.0f) < 1e-4f, "seed %u: amplitude %f (esperado 3)", seed, amp[i]);
            CHECK ((pos[i] - 1000) % 4800 == D, "seed %u: latência %lld (esperado %d)", seed, (long long) ((pos[i] - 1000) % 4800), D);
        }
        CHECK (std::abs (out[700 * n + 5]) < 1e-6f, "seed %u: programa não foi mutado", seed);
    }
    std::printf ("Teste 1 (ligados somam alinhados, desligados ficam fora): ok se nada falhou acima\n");

    // 2) Desligar e religar: o canal 1 toca um tom contínuo 0.5 (ligado),
    //    é desligado no ciclo 100 e religado no 500 tocando impulsos.
    //    O canal 0 fica sempre ligado (impulsos).
    for (unsigned seed = 1; seed <= 20; ++seed)
    {
        resetRegistry();
        std::vector<Tap> taps (2);
        taps[1].on = [] (int c) { return c < 100 || c >= 500; };
        taps[1].signal = [] (int64_t g) { return g < 500LL * 128 ? 0.5f : impulse (g); };

        auto out = run (1200, n, true, taps, seed);

        // a) Desligou: o tom some em no máximo ~3 blocos, com fade (sem degrau grande).
        float maxStep = 0.0f;
        for (int64_t i = 100 * n - 512; i < 100 * n + 1024; ++i)
            maxStep = std::max (maxStep, std::abs (out[(size_t) i + 1] - out[(size_t) i]));
        CHECK (maxStep < 0.02f, "seed %u: desligar deu clique (degrau %f)", seed, maxStep);
        CHECK (std::abs (out[104 * n]) < 1e-6f, "seed %u: tom continuou depois de desligar (%f)", seed, out[104 * n]);

        // b) Entre 104 e 499 só o canal 0 (impulsos de amplitude 1), nada de tom.
        bool clean = true;
        for (int64_t i = 104 * n; i < 500 * n; ++i)
        {
            const float v = out[(size_t) i];
            if (v > 0.5f ? std::abs (v - 1.0f) > 1e-4f : std::abs (v) > 1e-6f) { clean = false; break; }
        }
        CHECK (clean, "seed %u: saída suja com o canal 1 desligado", seed);

        // c) Religou: nada do tom velho (0.5) pode aparecer; impulsos somam 2.
        float maxNonPeak = 0.0f;
        for (int64_t i = 495 * n; i < 520 * n; ++i)
            if (out[(size_t) i] < 0.75f) maxNonPeak = std::max (maxNonPeak, std::abs (out[(size_t) i]));
        CHECK (maxNonPeak < 1e-6f, "seed %u: tocou áudio velho ao religar (%f)", seed, maxNonPeak);

        std::vector<int64_t> pos; std::vector<float> amp;
        peaksIn (out, 520 * n, 1200 * n, pos, amp);
        CHECK (! pos.empty(), "seed %u: sem impulsos depois de religar", seed);
        for (float a : amp) CHECK (std::abs (a - 2.0f) < 1e-4f, "seed %u: depois de religar amplitude %f (esperado 2)", seed, a);
    }
    std::printf ("Teste 2 (desligar com fade, sem áudio velho ao religar): ok se nada falhou acima\n");

    // 3) Todos desligados: programa volta.
    {
        resetRegistry();
        std::vector<Tap> taps (2);
        for (auto& t : taps) t.on = [] (int c) { return c < 200; };
        auto out = run (600, n, true, taps, 9);
        CHECK (std::abs (out[100 * n + 3]) < 1e-6f, "programa não mutou com PFL ligado");
        CHECK (std::abs (out[400 * n] - 0.01f) < 1e-6f, "programa não voltou com tudo desligado (%f)", out[400 * n]);
        std::printf ("Teste 3 (tudo desligado: programa volta): ok se nada falhou acima\n");
    }

    // 4) Sem relógio do host (modo aproximado): desligar ainda funciona.
    {
        int misaligned = 0, total = 0;
        for (unsigned seed = 1; seed <= 20; ++seed)
        {
            resetRegistry();
            std::vector<Tap> taps (3);
            taps[2].on = [] (int c) { return c < 300; };
            taps[2].signal = [] (int64_t) { return 0.3f; };
            auto out = run (1200, n, false, taps, seed);

            std::vector<int64_t> pos; std::vector<float> amp;
            peaksIn (out, 400 * n, 1200 * n, pos, amp);
            for (float a : amp) { ++total; if (std::abs (a - 2.0f) > 1e-4f) ++misaligned; }

            float leftover = 0.0f;
            for (int64_t i = 320 * n; i < 1200 * n; ++i)
                if (out[(size_t) i] < 0.5f) leftover = std::max (leftover, std::abs (out[(size_t) i]));
            CHECK (leftover < 1e-6f, "seed %u (sem relógio): canal desligado continuou tocando (%f)", seed, leftover);
        }
        std::printf ("Teste 4 (sem relógio do host, usando o do sistema com atraso aleatório): desligar ok; %d de %d impulsos desalinhados\n", misaligned, total);
    }

    // 5) Slot liberado e reaproveitado.
    {
        resetRegistry();
        auto& reg = registry();
        int a = reg.claim();
        uint32_t s1 = reg.slots[a].serial;
        reg.release (a);
        int b = reg.claim();
        CHECK (a == b && reg.slots[b].serial != s1, "reaproveitamento de slot errado");
        std::printf ("Teste 5 (reaproveitamento de slot): ok se nada falhou acima\n");
    }

    // 6) Monitor com bloco maior que os canais (256 x 128).
    {
        resetRegistry();
        std::vector<Tap> taps (3);
        Sim sim; sim.monitorBlockMultiple = 2;
        auto out = run (2000, n, true, taps, 3, sim);
        std::vector<int64_t> pos; std::vector<float> amp;
        peaksIn (out, 300 * n, 2000 * n, pos, amp);
        CHECK (! pos.empty(), "bloco misto: nenhum impulso");
        for (float a : amp) CHECK (std::abs (a - 3.0f) < 1e-4f, "bloco misto: amplitude %f", a);
        std::printf ("Teste 6 (Monitor com bloco 256, canais 128): ok se nada falhou acima\n");
    }

    // 7) Relógio dos canais com deslocamento fixo em relação ao do Monitor
    //    (o Logic pode carimbar entradas e saída com tempos diferentes).
    for (int64_t offset : { 300, -77, 1000 })
    {
        resetRegistry();
        std::vector<Tap> taps (3);
        taps[2].on = [] (int c) { return c >= 300 && c < 700; };
        Sim sim; sim.tapClockOffset = offset;
        auto out = run (1200, n, true, taps, 11, sim);

        std::vector<int64_t> pos; std::vector<float> amp;
        peaksIn (out, 350 * n, 690 * n, pos, amp);
        CHECK (! pos.empty(), "deslocamento %lld: nenhum impulso", (long long) offset);
        for (float a : amp) CHECK (std::abs (a - 3.0f) < 1e-4f, "deslocamento %lld: amplitude %f (esperado 3)", (long long) offset, a);

        pos.clear(); amp.clear();
        peaksIn (out, 720 * n, 1200 * n, pos, amp);
        for (float a : amp) CHECK (std::abs (a - 2.0f) < 1e-4f, "deslocamento %lld: depois de desligar amplitude %f (esperado 2)", (long long) offset, a);
    }
    std::printf ("Teste 7 (relógio dos canais deslocado do Monitor): ok se nada falhou acima\n");

    // 8) Reprodução (pós): o Logic processa em rajadas (blocos de 1024, 8 de cada vez,
    //    depois espera). Canais ligados tocam, desligados saem, sem áudio velho.
    for (unsigned seed = 1; seed <= 10; ++seed)
    {
        resetRegistry();
        const int nb = 1024;
        std::vector<Tap> taps (3);
        taps[2].on = [] (int c) { return c < 100 || c >= 200; };
        taps[2].signal = [] (int64_t g) { return g < 200LL * 1024 ? 0.5f : impulse (g); };
        Sim sim; sim.burst = 8;
        auto out = run (400, nb, true, taps, seed, sim);

        std::vector<int64_t> pos; std::vector<float> amp;
        peaksIn (out, 20LL * nb, 98LL * nb, pos, amp);
        CHECK (! pos.empty(), "rajadas seed %u: nenhum impulso", seed);
        for (float a : amp) CHECK (a > 0.5f && (std::abs (a - 2.5f) < 1e-3f || std::abs (a - 2.0f) < 1e-3f),
                                   "rajadas seed %u: amplitude %f com 3 canais (2 impulsos + tom 0.5)", seed, a);

        float leftover = 0.0f;
        for (int64_t i = 105LL * nb; i < 200LL * nb; ++i)
            if (out[(size_t) i] < 0.75f) leftover = std::max (leftover, std::abs (out[(size_t) i]));
        CHECK (leftover < 1e-6f, "rajadas seed %u: canal desligado continuou tocando (%f)", seed, leftover);

        float old = 0.0f;
        for (int64_t i = 198LL * nb; i < 215LL * nb; ++i)
            if (out[(size_t) i] < 0.75f) old = std::max (old, std::abs (out[(size_t) i]));
        CHECK (old < 1e-6f, "rajadas seed %u: tocou áudio velho ao religar (%f)", seed, old);

        pos.clear(); amp.clear();
        peaksIn (out, 220LL * nb, 400LL * nb, pos, amp);
        CHECK (! pos.empty(), "rajadas seed %u: sem impulsos depois de religar", seed);
        for (float a : amp) CHECK (std::abs (a - 3.0f) < 1e-4f, "rajadas seed %u: depois de religar amplitude %f (esperado 3)", seed, a);
    }
    std::printf ("Teste 8 (reprodução em rajadas, blocos de 1024): ok se nada falhou acima\n");

    // 9) Salto de posição (locate / volta do ciclo) com tudo tocando.
    for (int64_t jump : { -300000LL, 500000LL, -1000LL })
    {
        resetRegistry();
        std::vector<Tap> taps (3);
        Sim sim; sim.jumpAtCycle = 600; sim.jumpBy = jump;
        auto out = run (1400, n, true, taps, 5, sim);

        std::vector<int64_t> pos; std::vector<float> amp;
        peaksIn (out, 650LL * n, 1400LL * n, pos, amp);
        CHECK (! pos.empty(), "salto %lld: sem impulsos depois do salto", (long long) jump);
        for (float a : amp) CHECK (std::abs (a - 3.0f) < 1e-4f, "salto %lld: amplitude %f depois do salto (esperado 3)", (long long) jump, a);

        float junk = 0.0f;
        for (int64_t i = 590LL * n; i < 1400LL * n; ++i)
        {
            const float v = out[(size_t) i];
            if (v > 0.5f ? (std::abs (v - 3.0f) > 1e-4f && std::abs (v - 2.0f) > 1e-4f && std::abs (v - 1.0f) > 1e-4f) : std::abs (v) > 1e-6f)
                junk = std::max (junk, std::abs (v));
        }
        CHECK (junk < 1e-6f, "salto %lld: lixo na saída perto do salto (%f)", (long long) jump, junk);
    }
    std::printf ("Teste 9 (salto de posição: locate / ciclo): ok se nada falhou acima\n");

    std::printf ("\n%s (%d falhas)\n", failures == 0 ? "TUDO OK" : "HOUVE FALHAS", failures);
    return failures == 0 ? 0 : 1;
}
