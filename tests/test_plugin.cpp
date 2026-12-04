// Teste do plugin inteiro (processador + interface), sem host:
// cria várias instâncias como o Logic faria, troca a função para Monitor,
// "liga" e "desliga" plugins de canal (desligado = o host não chama processBlock,
// ou chama processBlockBypassed), processa em ordem aleatória e confere.
// Também salva prints das telas (Canal e Monitor) em PNG.

#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <random>

using namespace juce;

namespace pflhost
{
    extern thread_local double       renderSampleTime;
    extern thread_local unsigned int renderTimeFlags;
}

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "FALHOU: " << msg << std::endl; } } while (0)

struct FakePlayHead final : AudioPlayHead
{
    int64_t hostNs = 0;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        if (hostNs != 0) info.setHostTimeNs ((uint64_t) hostNs);
        return info;
    }
};

static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }

static void setParam (PflAudioProcessor& p, const String& id, float normalised)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (normalised);
}

static void snapshot (PflAudioProcessor& p, const File& out, std::function<void()> beforeShot = {})
{
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    pump (200);
    for (int i = 0; i < 12; ++i) { if (beforeShot) beforeShot(); pump (25); }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    FileOutputStream os (out);
    os.setPosition (0); os.truncate();
    PNGImageFormat().writeImageToStream (img, os);
    std::cout << "print: " << out.getFullPathName() << " (" << img.getWidth() << "x" << img.getHeight() << ")" << std::endl;
}

int main()
{
    ScopedJuceInitialiser_GUI gui;
    const double sr = 48000.0;
    const int n = 128;

    // Canais: um mono e três estéreo. Monitor estéreo.
    OwnedArray<PflAudioProcessor> taps;
    StringArray names { "BUMBO", "CAIXA-TOP", "BAIXO-LO", "BRANCO" };

    for (int k = 0; k < 4; ++k)
    {
        auto* p = taps.add (new PflAudioProcessor());
        AudioProcessor::BusesLayout l;
        const auto set = k == 0 ? AudioChannelSet::mono() : AudioChannelSet::stereo();
        l.inputBuses.add (set); l.outputBuses.add (set);
        CHECK (p->setBusesLayout (l), "layout do canal " << k);
        AudioProcessor::TrackProperties tp; tp.name = names[k];
        p->updateTrackProperties (tp);
    }

    PflAudioProcessor monitor;
    setParam (monitor, "mode", 1.0f);
    pump (300);

    CHECK (monitor.getActiveMode() == PflAudioProcessor::modeMonitor, "Monitor não entrou no modo Monitor");
    CHECK (pfl::registry().monitorCount.load() == 1, "contagem de Monitores");
    CHECK (pfl::registry().numClaimed() == 4, "deveria haver 4 canais registrados, há " << pfl::registry().numClaimed());
    CHECK (String::fromUTF8 (pfl::registry().slots[taps[1]->getSlot()].name) == "CAIXA-TOP", "nome do canal não chegou ao registro");

    std::vector<FakePlayHead> heads (5);
    for (int k = 0; k < 4; ++k) { taps[k]->setPlayHead (&heads[k]); taps[k]->prepareToPlay (sr, n); }
    monitor.setPlayHead (&heads[4]);
    monitor.prepareToPlay (sr, n);

    // useSampleClock: como o Logic faz (sem host time; só o sample time do carimbo do AU).
    auto runScenario = [&] (bool useSampleClock, int64_t offsetCycles)
    {
        std::mt19937 rng (42);
        const int cycles = 1500;
        std::vector<float> monOut ((size_t) cycles * n);
        MidiBuffer midi;
        bool passthroughOk = true;

        // Plugin ligado em cada canal, por ciclo:
        //  BUMBO e BAIXO-LO: ligados de 100 a 899. CAIXA-TOP: sempre desligado (não processado).
        //  BRANCO: desligado com o host chamando processBlockBypassed.
        auto isOn = [] (int k, int c) { return (k == 0 || k == 2) && c >= 100 && c < 900; };

        for (int c = 0; c < cycles; ++c)
        {
            const int64_t g0 = (int64_t) c * n;
            const int64_t gAbs = (offsetCycles + c) * (int64_t) n;
            const int64_t host = 7'000'000'000LL + (int64_t) std::llround ((double) gAbs * 1e9 / sr);
            for (auto& h : heads) h.hostNs = useSampleClock ? 0 : host;
            pflhost::renderSampleTime = (double) gAbs;
            pflhost::renderTimeFlags  = useSampleClock ? 1u : 0u;

            std::vector<int> order { 0, 1, 2, 3, 4 };
            std::shuffle (order.begin(), order.end(), rng);

            for (int who : order)
            {
                if (who < 4)
                {
                    auto* p = taps[who];
                    AudioBuffer<float> buf (p->getTotalNumInputChannels(), n);
                    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                        for (int i = 0; i < n; ++i)
                            buf.setSample (ch, i, ((g0 + i) % 4800 == 1000) ? 1.0f : 0.0f);
                    AudioBuffer<float> copy (buf);

                    if (who == 3)               { p->processBlockBypassed (buf, midi); continue; }
                    if (! isOn (who, c))        continue;
                    p->processBlock (buf, midi);
                    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                        for (int i = 0; i < n; ++i)
                            if (buf.getSample (ch, i) != copy.getSample (ch, i)) passthroughOk = false;
                }
                else
                {
                    AudioBuffer<float> buf (2, n);
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < n; ++i)
                            buf.setSample (ch, i, 0.01f);
                    monitor.processBlock (buf, midi);
                    for (int i = 0; i < n; ++i)
                        monOut[(size_t) (g0 + i)] = buf.getSample (0, i);
                }
            }
        }

        const String label = useSampleClock ? String::fromUTF8 ("relógio de amostras") : String ("host time");
        CHECK (passthroughOk, label << ": o canal alterou o áudio (deveria passar intacto)");

        int peaks = 0; bool ampOk = true, latOk = true;
        const int D = monitor.getMixer().delayFrames();
        for (int64_t i = 200 * n; i < 880 * n; ++i)
            if (monOut[(size_t) i] > 0.5f)
            {
                ++peaks;
                if (std::abs (monOut[(size_t) i] - 2.0f) > 1e-4f) ampOk = false;
                if ((i - 1000) % 4800 != D) latOk = false;
            }
        CHECK (peaks > 0, label << ": nenhum impulso no Monitor");
        CHECK (ampOk, label << ": BUMBO e BAIXO-LO não chegaram alinhados (soma deveria ser 2)");
        CHECK (latOk, label << ": latência do PFL diferente de " << D);
        CHECK (std::abs (monOut[50 * n] - 0.01f) < 1e-6f, label << ": programa não passou sem PFL");
        CHECK (std::abs (monOut[500 * n + 3]) < 1e-6f, label << ": programa não foi mutado durante o PFL");
        CHECK (std::abs (monOut[1400 * n] - 0.01f) < 1e-6f, label << ": programa não voltou depois de desligar");
        CHECK (monitor.getMixer().clockKindUsed() == (useSampleClock ? 2 : 1), label << ": relógio usado errado");
        std::cout << "Áudio (" << label << "): " << peaks << " impulsos, latência do PFL " << D << " amostras ("
                  << String (1000.0 * D / sr, 1) << " ms)" << std::endl;
    };

    MidiBuffer midi;
    runScenario (false, 0);
    pump (300);   // tempo real passa: os canais ficam "desligados" antes do próximo cenário
    runScenario (true, 100000);
    pump (300);

    // Estado salvo: a função Monitor e o nome digitado voltam ao reabrir o projeto.
    {
        MemoryBlock mb;
        monitor.getStateInformation (mb);
        PflAudioProcessor restored;
        restored.setStateInformation (mb.getData(), (int) mb.getSize());
        pump (300);
        CHECK (restored.getActiveMode() == PflAudioProcessor::modeMonitor, "função Monitor não foi restaurada");

        taps[1]->setCustomName ("CAIXA (cima)");
        MemoryBlock mb2;
        taps[1]->getStateInformation (mb2);
        PflAudioProcessor restoredTap;
        restoredTap.setStateInformation (mb2.getData(), (int) mb2.getSize());
        pump (200);
        CHECK (restoredTap.getCustomName() == "CAIXA (cima)", "nome digitado não foi restaurado");
        CHECK (restoredTap.getActiveMode() == PflAudioProcessor::modeChannel, "canal restaurado no modo errado");
    }
    pump (200);
    CHECK (pfl::registry().monitorCount.load() == 1, "contagem de Monitores após fechar instâncias: " << pfl::registry().monitorCount.load());

    // Prints das telas. Para o canal aparecer "ligado", ele precisa ser processado.
    auto dir = File ("/home/claude/pfl-solo/prints");
    dir.createDirectory();
    taps[1]->setCustomName ({});

    int64_t shotCycle = 1000000;
    auto feed = [&] (std::initializer_list<int> which)
    {
        pflhost::renderSampleTime = (double) (shotCycle++ * n);
        pflhost::renderTimeFlags = 1u;
        for (int k : which)
            {
                AudioBuffer<float> buf (taps[k]->getTotalNumInputChannels(), n);
                for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                    for (int i = 0; i < n; ++i) buf.setSample (ch, i, 0.3f * std::sin ((float) i * 0.1f));
                taps[k]->processBlock (buf, midi);
            }
    };

    snapshot (*taps[2], dir.getChildFile ("tela-canal-ligado.png"), [&] { feed ({ 2 }); });
    pump (300);   // passa o tempo: o canal 2 para de ser processado = desligado
    snapshot (*taps[1], dir.getChildFile ("tela-canal-desligado.png"));

    // Mais canais para o print do Monitor ficar parecido com o real.
    OwnedArray<PflAudioProcessor> extra;
    StringArray more { "CAIXA-BOT", "CAIXA-ARO", "TOM-1", "TOM-2", "SURDO-1", "CHIMBAL", "OVERS", "BAIXO-HI",
                       "GUITARRA", "VIOLAO", "TECLADO-1", "AMARELO", "VERMELHO", "AZUL", "BACK BRANCO", "CORAL" };
    for (auto& nm : more)
    {
        auto* p = extra.add (new PflAudioProcessor());
        AudioProcessor::TrackProperties tp; tp.name = nm; p->updateTrackProperties (tp);
    }
    pump (300);
    // O aux de monitor recebendo a LIVE (como no passo 2 do README): sem aviso laranja.
    auto feedMonitor = [&]
    {
        pflhost::renderSampleTime = (double) ((shotCycle - 1) * n);
        pflhost::renderTimeFlags = 1u;
        AudioBuffer<float> buf (2, n);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i) buf.setSample (ch, i, 0.1f * std::sin ((float) i * 0.05f));
        monitor.processBlock (buf, midi);
    };

    // Sem nada chegando no aux: o Monitor avisa (aviso de montagem).
    {
        std::unique_ptr<AudioProcessorEditor> ed (monitor.createEditor());
        for (int i = 0; i < 12; ++i) { pump (25); }
        auto* mp = dynamic_cast<PflEditor*> (ed.get());
        CHECK (mp != nullptr && mp->getSetupWarningForTest().contains (String::fromUTF8 ("não está sendo processado")),
               "Monitor sem processamento deveria avisar");
        for (int i = 0; i < 260; ++i) { AudioBuffer<float> z (2, n); z.clear(); monitor.processBlock (z, midi); pump (10); }
        CHECK (mp != nullptr && mp->getSetupWarningForTest().contains (String::fromUTF8 ("Não está chegando nada")),
               "Monitor sem sinal deveria avisar: " << (mp ? mp->getSetupWarningForTest() : String()));
        for (int i = 0; i < 20; ++i) { feedMonitor(); pump (10); }
        CHECK (mp != nullptr && mp->getSetupWarningForTest().isEmpty(), "Monitor recebendo a LIVE não deveria avisar");
    }

    snapshot (monitor, dir.getChildFile ("tela-monitor.png"), [&] { feed ({ 0, 2 }); feedMonitor(); });

    std::cout << std::endl << (failures == 0 ? "TUDO OK" : "HOUVE FALHAS") << " (" << failures << " falhas)" << std::endl;
    return failures == 0 ? 0 : 1;
}
