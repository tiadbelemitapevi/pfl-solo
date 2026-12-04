// PFL Solo — núcleo compartilhado entre todas as instâncias do plugin.
//
// Todas as instâncias carregadas no mesmo processo (o Logic carrega AUs nativos
// dentro do próprio processo) enxergam o mesmo Registry, porque é um static do
// mesmo binário.
//
// O PFL é ligado e desligado pelo botão de liga/desliga do próprio insert:
//  - Instância "Canal" LIGADA: o Logic a processa, ela copia o áudio do canal
//    (pós-plugins, pré-fader) para o seu Slot. O Monitor vê o Slot sendo
//    alimentado e toca esse canal.
//  - Instância "Canal" DESLIGADA (bypass): o Logic para de processá-la, o Slot
//    para de receber áudio e o Monitor tira o canal (com fade).
//
// Este arquivo não depende do JUCE, para poder ser testado isoladamente.

#pragma once

#include <algorithm>
#include <climits>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace pfl
{

constexpr int kMaxSlots   = 128;
constexpr int kRingFrames = 65536;              // ~1,4 s a 48 kHz (potência de 2): folga para o
                                                // processamento adiantado da reprodução
constexpr int kRingMask   = kRingFrames - 1;
constexpr int kMaxNameLen = 48;
constexpr int kMaxChunk   = 4096;               // maior bloco processado de uma vez no Monitor

//==============================================================================
struct Slot
{
    std::atomic<int>      claimed     { 0 };    // 1 = ocupado por uma instância Canal
    std::atomic<uint32_t> serial      { 0 };    // muda a cada nova ocupação
    std::atomic<int64_t>  writePos    { 0 };    // total de frames já escritos
    std::atomic<int64_t>  runStart    { 0 };    // onde começou o trecho contínuo atual
    std::atomic<int>      lastBlock   { 128 };  // tamanho do último bloco escrito
    std::atomic<int64_t>  lastWallNs  { 0 };    // relógio do sistema no último bloco (para a tela)
    std::atomic<float>    level       { 0.0f }; // pico com decaimento (para o medidor)
    std::atomic<int>      runCount    { 0 };    // quantos trechos novos (diagnóstico)

    // Carimbo do último bloco escrito, protegido por seqlock.
    std::atomic<uint32_t> stampSeq    { 0 };
    std::atomic<int64_t>  stampTimeNs { 0 };    // relógio do Logic no ciclo (em ns)
    std::atomic<int>      stampKind   { 0 };    // 0 = sem relógio, 1 = host, 2 = amostras
    std::atomic<int64_t>  stampWallNs { 0 };    // relógio do sistema no mesmo bloco
    std::atomic<int64_t>  stampPos    { 0 };    // writePos no início desse bloco
    std::atomic<double>   sampleRate  { 48000.0 };

    // Nome mostrado no painel. Só é lido e escrito na thread de mensagens.
    char name[kMaxNameLen] {};

    // Áudio (L/R; canal mono é duplicado). Escrito só pelo dono do slot.
    float ring[2][kRingFrames] {};
};

//==============================================================================
struct Registry
{
    Slot slots[kMaxSlots];

    std::atomic<uint32_t> nextSerial   { 1 };
    std::atomic<int>      maxBlock     { 128 };
    std::atomic<int>      monitorCount { 0 };

    // Thread de mensagens.
    int claim() noexcept
    {
        for (int i = 0; i < kMaxSlots; ++i)
        {
            int expected = 0;

            if (slots[i].claimed.compare_exchange_strong (expected, 1))
            {
                // O novo dono ainda não começou a processar: dá para zerar tudo.
                auto& s = slots[i];
                s.writePos.store (0);
                s.runStart.store (0);
                s.level.store (0.0f);
                s.lastWallNs.store (0);
                s.stampTimeNs.store (0);
                s.stampKind.store (0);
                s.stampWallNs.store (0);
                s.stampPos.store (0);
                s.name[0] = 0;
                s.serial.store (nextSerial.fetch_add (1));
                return i;
            }
        }

        return -1;
    }

    void release (int i) noexcept
    {
        if (i < 0 || i >= kMaxSlots)
            return;

        slots[i].serial.store (0);
        slots[i].claimed.store (0);
    }

    int numClaimed() const noexcept
    {
        int n = 0;
        for (auto& s : slots)
            n += s.claimed.load (std::memory_order_relaxed);
        return n;
    }

    // Qualquer thread (inclusive a de áudio): só cresce.
    void noteBlockSize (int n) noexcept
    {
        int cur = maxBlock.load (std::memory_order_relaxed);
        while (n > cur && ! maxBlock.compare_exchange_weak (cur, n)) {}
    }
};

inline Registry& registry() noexcept
{
    static Registry r;
    return r;
}

// Para a tela: o canal está ligado (sendo processado) agora?
inline bool isSlotLive (const Slot& s, int64_t nowWallNs) noexcept
{
    const int64_t last = s.lastWallNs.load (std::memory_order_relaxed);
    return s.claimed.load (std::memory_order_relaxed) == 1 && last != 0 && nowWallNs - last < 400'000'000;
}

//==============================================================================
// Thread de áudio da instância Canal. O áudio passa intacto; só é copiado.
// clockNs/clockKind: relógio do Logic neste ciclo (kind 0 = não há).
// newRun = o plugin acabou de ser ligado (ou é o primeiro bloco): o que estiver
// antes no buffer é áudio velho e não pode ser tocado.
inline void writeTapBlock (Slot& s, const float* const* ch, int numCh, int n,
                           int64_t clockNs, int clockKind, double sampleRate,
                           bool newRun, int64_t wallNs) noexcept
{
    if (n <= 0 || numCh <= 0)
        return;

    const int64_t w = s.writePos.load (std::memory_order_relaxed);
    float pk = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const int   idx = (int) ((w + i) & kRingMask);
        const float l   = ch[0][i];
        const float r   = numCh > 1 ? ch[1][i] : l;
        s.ring[0][idx] = l;
        s.ring[1][idx] = r;
        pk = std::max (pk, std::max (std::abs (l), std::abs (r)));
    }

    if (newRun)
    {
        s.runStart.store (w, std::memory_order_relaxed);
        s.runCount.fetch_add (1, std::memory_order_relaxed);
    }

    s.lastBlock.store (n, std::memory_order_relaxed);

    // Carimbo (seqlock): ímpar enquanto escreve, par quando consistente.
    const uint32_t seq = s.stampSeq.load (std::memory_order_relaxed);
    s.stampSeq.store (seq + 1, std::memory_order_relaxed);
    std::atomic_thread_fence (std::memory_order_release);
    s.stampTimeNs.store (clockKind != 0 ? clockNs : 0, std::memory_order_relaxed);
    s.stampKind.store (clockKind, std::memory_order_relaxed);
    s.stampWallNs.store (wallNs, std::memory_order_relaxed);
    s.stampPos.store (w, std::memory_order_relaxed);
    s.sampleRate.store (sampleRate, std::memory_order_relaxed);
    s.stampSeq.store (seq + 2, std::memory_order_release);

    s.writePos.store (w + n, std::memory_order_release);
    s.lastWallNs.store (wallNs, std::memory_order_relaxed);

    float lv = newRun ? 0.0f : s.level.load (std::memory_order_relaxed);
    lv *= std::exp (-(float) n / (float) (sampleRate * 0.3));
    s.level.store (std::max (lv, pk), std::memory_order_relaxed);
}

struct Stamp
{
    int64_t timeNs = 0;
    int     kind   = 0;
    int64_t wallNs = 0;
    int64_t pos    = 0;
    double  sr     = 48000.0;
};

inline bool readStamp (const Slot& s, Stamp& st) noexcept
{
    for (int attempt = 0; attempt < 8; ++attempt)
    {
        const uint32_t s1 = s.stampSeq.load (std::memory_order_acquire);
        if (s1 & 1u)
            continue;

        st.timeNs = s.stampTimeNs.load (std::memory_order_relaxed);
        st.kind   = s.stampKind.load (std::memory_order_relaxed);
        st.wallNs = s.stampWallNs.load (std::memory_order_relaxed);
        st.pos    = s.stampPos.load (std::memory_order_relaxed);
        st.sr     = s.sampleRate.load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);

        if (s.stampSeq.load (std::memory_order_relaxed) == s1)
            return true;
    }

    return false;
}

//==============================================================================
// Motor da instância Monitor. Uma por instância; só a thread de áudio mexe nele.
class MonitorMixer
{
public:
    void prepare (double sr) noexcept
    {
        sampleRate = sr > 0 ? sr : 48000.0;
        for (auto& r : readers)
            r = {};
        programGain = 1.0f;
        clockLag = 0;
    }

    // io: 1 ou 2 canais, processados no lugar.
    // clockNs/clockKind: relógio do Logic neste ciclo (kind 0 = não há).
    // wallNs: relógio do sistema agora.
    // pflGain: volume do PFL (linear). programGainDuringPfl: quanto do programa
    // (o que chega no aux) continua tocando enquanto há PFL ligado (0 = mudo).
    void process (float* const* io, int numCh, int n, int64_t clockNs, int clockKind, int64_t wallNs,
                  float pflGain, float programGainDuringPfl) noexcept
    {
        int offset = 0;

        while (offset < n)
        {
            const int chunk = std::min (kMaxChunk, n - offset);
            float* ptrs[2] = { io[0] + offset, numCh > 1 ? io[1] + offset : nullptr };
            const int64_t off = (int64_t) std::llround ((double) offset * 1.0e9 / sampleRate);
            processChunk (ptrs, numCh, chunk, clockKind != 0 ? clockNs + off : 0, clockKind,
                          wallNs + off, pflGain, programGainDuringPfl);
            offset += chunk;
        }
    }

    // Para a tela (atualizado a cada bloco):
    int numAudible() const noexcept   { return audibleCount.load (std::memory_order_relaxed); }
    int numExact() const noexcept     { return exactCount.load (std::memory_order_relaxed); }
    int numMisaligned() const noexcept{ return misalignedCount.load (std::memory_order_relaxed); }
    int delayFrames() const noexcept  { return currentDelay.load (std::memory_order_relaxed); }
    int clockKindUsed() const noexcept{ return lastClockKind.load (std::memory_order_relaxed); }
    int monitorBlock() const noexcept { return lastMonitorBlock.load (std::memory_order_relaxed); }
    int slotDt (int i) const noexcept { return diagDt[i].load (std::memory_order_relaxed); }
    int slotBlock (int i) const noexcept { return diagBlock[i].load (std::memory_order_relaxed); }
    // 0 = tocou, 1 = desligado, 2 = sem dados, 3 = antes do início do trecho, 4 = esperando relógio,
    // 5 = salto de posição, 6 = sem posição
    int slotOutcome (int i) const noexcept { return diagOutcome[i].load (std::memory_order_relaxed); }
    int slotPathKind (int i) const noexcept { return diagPath[i].load (std::memory_order_relaxed); }

private:
    struct Reader
    {
        uint32_t serial      = 0;
        int64_t  readPos     = 0;
        int64_t  lastWrite   = -1;
        int64_t  lastRun     = -1;
        int64_t  baseDt      = INT64_MIN;   // menor diferença de relógio vista (canal -> Monitor)
        int      disagree    = 0;           // blocos em que o relógio diz "parado" e o sistema diz "ativo"
        int      waitClock   = 0;           // blocos esperando o relógio do canal ficar confiável
        bool     lastExact   = false;       // a última leitura foi pelo relógio do Logic
        bool     synced      = false;
        float    gain        = 0.0f;
    };

    // Atraso do PFL: um bloco (o canal pode ser processado depois do Monitor no
    // mesmo ciclo) + uma folga, que também serve para o fade ao desligar.
    static int delayFor (int maxBlock) noexcept
    {
        return std::clamp (maxBlock + std::max (128, maxBlock / 4), 256, kRingFrames / 4);
    }

    void processChunk (float* const* io, int numCh, int n, int64_t clockNs, int clockKind, int64_t wallNs,
                       float pflGain, float programGainDuringPfl) noexcept
    {
        auto& reg = registry();

        // Maior bloco entre o Monitor e os canais ativos agora.
        int maxB = n;
        for (auto& s : reg.slots)
        {
            if (s.claimed.load (std::memory_order_relaxed) != 1) continue;
            const int64_t lw = s.lastWallNs.load (std::memory_order_relaxed);
            if (lw != 0 && wallNs - lw < 200'000'000)
                maxB = std::max (maxB, std::min (s.lastBlock.load (std::memory_order_relaxed), kMaxChunk));
        }

        const int    D         = delayFor (maxB);
        const float  rampStep  = 1.0f / (float) (0.005 * sampleRate);   // 5 ms
        const double nNs       = (double) n * 1.0e9 / sampleRate;

        std::fill (accL, accL + n, 0.0f);
        std::fill (accR, accR + n, 0.0f);
        int audible = 0, exactN = 0, misalignedN = 0;
        int64_t newLag = 0;

        for (int i = 0; i < kMaxSlots; ++i)
        {
            auto& s  = reg.slots[i];
            auto& st = readers[i];

            if (s.claimed.load (std::memory_order_acquire) != 1)
            {
                st = {};
                continue;
            }

            const uint32_t serial = s.serial.load (std::memory_order_acquire);
            if (serial != st.serial)
            {
                st = {};
                st.serial = serial;
            }

            const int64_t w = s.writePos.load (std::memory_order_acquire);
            if (w == 0)
                continue;   // nunca foi ligado

            // 1) O canal está ligado (sendo processado pelo Logic)?
            //    Ao vivo o Logic processa tudo bloco a bloco; na reprodução (pós)
            //    processa adiantado e em rajadas, e a posição pode saltar (locate,
            //    ciclo). Por isso o relógio do Logic manda, e o do sistema só
            //    confirma de longe.
            bool    live       = false;
            bool    haveTarget = false;
            int64_t target     = 0;
            Stamp   sp;

            if (readStamp (s, sp) && sp.wallNs != 0)
            {
                const int    tapBlock   = std::max (1, s.lastBlock.load (std::memory_order_relaxed));
                const double tapBlockNs = (double) tapBlock * 1.0e9 / sp.sr;

                const int64_t wdt = wallNs - sp.wallNs;
                const bool wallFresh  = wdt > -50'000'000 && (double) wdt <= 3.0 * tapBlockNs + nNs + 3.0e6;
                const bool wallRecent = wdt > -500'000'000 && wdt <= 500'000'000;

                if (clockKind != 0 && sp.kind == clockKind && sp.timeNs != 0)
                {
                    // Relógio do Logic (exato). A diferença entre o relógio do
                    // Monitor e o do canal pode ter um deslocamento fixo; o que
                    // importa é que ela não cresça: crescendo, o canal parou.
                    const int64_t dt  = clockNs - sp.timeNs;
                    const int64_t dtS = (int64_t) std::llround ((double) dt * 1.0e-9 * sp.sr);
                    st.waitClock = 0;

                    if (std::llabs (dtS) > (int64_t) sp.sr)
                    {
                        // Carimbo de antes de um salto de posição: este bloco fica de fora.
                        live = false;
                        diagOutcome[i].store (5, std::memory_order_relaxed);
                    }
                    else
                    {
                        const int64_t run = s.runStart.load (std::memory_order_relaxed);

                        if (run != st.lastRun) { st.lastRun = run; st.baseDt = INT64_MIN; st.disagree = 0; }
                        if (st.baseDt == INT64_MIN || dtS < st.baseDt) st.baseDt = dtS;

                        const bool clockLive = dtS <= st.baseDt + tapBlock + n / 2;
                        live = wallRecent && clockLive;

                        if (wallFresh && ! clockLive)
                        {
                            // O sistema diz que o canal está sendo processado agora, mas
                            // o relógio discorda há muito tempo: refaz a referência.
                            if (++st.disagree > 20) { st.baseDt = dtS; st.disagree = 0; live = true; }
                        }
                        else
                        {
                            st.disagree = 0;
                        }

                        // Posição-alvo: todos os canais ficam alinhados entre si pelo
                        // relógio do Logic, não importa em que ordem foram processados.
                        // clockLag compensa canais cujo relógio vem atrasado em relação
                        // ao do Monitor (igual para todos, então não desalinha).
                        target = sp.pos + dtS - D - clockLag;
                        haveTarget = true;
                        st.lastExact = true;
                        diagPath[i].store (2, std::memory_order_relaxed);

                        if (live)
                        {
                            ++exactN;
                            newLag = std::max<int64_t> (newLag, st.baseDt);
                            diagDt[i].store ((int) std::clamp<int64_t> (dtS, -1000000, 1000000), std::memory_order_relaxed);
                            diagBlock[i].store (tapBlock, std::memory_order_relaxed);
                        }
                    }
                }
                else if (clockKind == 0 && st.lastExact && st.synced)
                {
                    // O relógio do Monitor falhou só neste bloco (salto de posição):
                    // segue lendo em sequência, sem realinhar.
                    live = wallRecent;
                }
                else if (clockKind != 0 && sp.kind == 0 && ! st.synced && st.waitClock < 4)
                {
                    // O canal acabou de ser ligado e o relógio dele ainda não é
                    // confiável: espera uns blocos antes de entrar.
                    ++st.waitClock;
                    live = false;
                    diagOutcome[i].store (4, std::memory_order_relaxed);
                }
                else
                {
                    // Sem relógio do Logic: usa o do sistema, arredondando para
                    // blocos inteiros (o momento exato dentro do ciclo varia).
                    live = wallFresh;
                    target = sp.pos + (int64_t) std::llround ((double) wdt / tapBlockNs) * tapBlock - D;
                    haveTarget = true;
                    st.lastExact = false;
                    diagPath[i].store (1, std::memory_order_relaxed);
                }
            }

            st.lastWrite = w;

            if (! live && st.gain <= 0.0f)
            {
                st.synced = false;
                if (diagOutcome[i].load (std::memory_order_relaxed) < 4) diagOutcome[i].store (1, std::memory_order_relaxed);
                continue;
            }

            // 2) Posição de leitura.
            if (live && haveTarget)
            {
                if (! st.synced)
                {
                    st.readPos = target;
                    st.synced  = true;
                }
                else
                {
                    // Corrige se saiu do alinhamento (com o relógio do Logic, meio
                    // bloco de tolerância; sem ele, só se escapar bastante).
                    const int64_t tol = st.lastExact ? std::max (8, n / 2) : (int64_t) (1.5 * maxB);
                    if (std::llabs (st.readPos - target) > tol)
                        st.readPos = target;
                }
            }
            else if (! st.synced)
            {
                diagOutcome[i].store (6, std::memory_order_relaxed);
                continue;   // ainda não há como posicionar a leitura
            }

            // 3) Mistura, com fade. Desligando: fade rápido dentro do que ainda há no buffer.
            const int64_t runStart = s.runStart.load (std::memory_order_relaxed);
            const int64_t avail    = w - st.readPos;

            // Desligando: toca o que ainda houver no buffer, com fade até zero.
            const int count = live ? n : (int) std::clamp<int64_t> (avail, 0, n);

            if (st.readPos < 0 || avail > kRingFrames - 2 * maxB || (live && avail < n) || count <= 0)
            {
                diagOutcome[i].store (2, std::memory_order_relaxed);
                if (! live) { st.gain = 0.0f; st.synced = false; }
                st.readPos += n;
                continue;
            }

            const float targetGain = live ? 1.0f : 0.0f;
            const float step = live ? rampStep : std::max (rampStep, st.gain / (float) count);
            float g = st.gain;

            for (int k = 0; k < count; ++k)
            {
                const int64_t pos = st.readPos + k;
                if (pos < runStart)
                    continue;   // áudio de antes de o plugin ser ligado: não toca

                if (g < targetGain)      g = std::min (targetGain, g + step);
                else if (g > targetGain) g = std::max (targetGain, g - step);

                const int idx = (int) (pos & kRingMask);
                accL[k] += s.ring[0][idx] * g;
                accR[k] += s.ring[1][idx] * g;
            }

            diagOutcome[i].store (st.readPos + count <= runStart ? 3 : 0, std::memory_order_relaxed);
            st.gain = live ? g : (count < n ? 0.0f : g);
            st.readPos += n;

            if (live)
                ++audible;
            else if (st.gain <= 0.0f)
                st.synced = false;
        }

        clockLag = std::clamp<int64_t> (newLag, 0, kRingFrames / 4);
        audibleCount.store (audible, std::memory_order_relaxed);
        exactCount.store (exactN, std::memory_order_relaxed);
        misalignedCount.store (misalignedN, std::memory_order_relaxed);
        currentDelay.store (D + (int) clockLag, std::memory_order_relaxed);
        lastClockKind.store (clockKind, std::memory_order_relaxed);
        lastMonitorBlock.store (n, std::memory_order_relaxed);

        const float progTarget = audible > 0 ? programGainDuringPfl : 1.0f;
        const float progStep   = 1.0f / (float) (0.020 * sampleRate); // 20 ms
        float pg = programGain;

        if (numCh > 1)
        {
            for (int k = 0; k < n; ++k)
            {
                if (pg < progTarget)      pg = std::min (progTarget, pg + progStep);
                else if (pg > progTarget) pg = std::max (progTarget, pg - progStep);

                io[0][k] = io[0][k] * pg + accL[k] * pflGain;
                io[1][k] = io[1][k] * pg + accR[k] * pflGain;
            }
        }
        else
        {
            for (int k = 0; k < n; ++k)
            {
                if (pg < progTarget)      pg = std::min (progTarget, pg + progStep);
                else if (pg > progTarget) pg = std::max (progTarget, pg - progStep);

                io[0][k] = io[0][k] * pg + 0.5f * (accL[k] + accR[k]) * pflGain;
            }
        }

        programGain = pg;
    }

    double sampleRate  = 48000.0;
    float  programGain = 1.0f;
    int64_t clockLag   = 0;
    std::atomic<int> audibleCount { 0 }, exactCount { 0 }, misalignedCount { 0 };
    std::atomic<int> currentDelay { 256 }, lastClockKind { 0 }, lastMonitorBlock { 0 };
    std::atomic<int> diagDt[kMaxSlots] {};
    std::atomic<int> diagBlock[kMaxSlots] {};
    std::atomic<int> diagOutcome[kMaxSlots] {};
    std::atomic<int> diagPath[kMaxSlots] {};
    Reader readers[kMaxSlots];
    float  accL[kMaxChunk] {};
    float  accR[kMaxChunk] {};
};

} // namespace pfl
