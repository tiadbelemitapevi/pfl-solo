# PFL Solo — o PFL da mesa de som, no Logic Pro

**PFL Solo** é um plugin Audio Unit para macOS que traz para o Logic Pro o botão **PFL** das mesas de som. Com ele você ouve um ou mais canais sozinhos no fone, **sem mudar nada no que sai para a transmissão ou para a gravação**.

**[⬇️ Baixar o instalador (página de Releases)](https://github.com/tiadbelemitapevi/pfl-solo/releases/latest)**

> **Antes de colocar o plugin:** crie um **aux de monitor** que sai no fone e **mande a LIVE para ele** por um envio. Só depois coloque o PFL Solo nesse aux (função Monitor) e nas trilhas (função Canal). O passo a passo está em [Como montar](#como-montar-siga-nesta-ordem).

![Janela do Monitor com dois canais em PFL](docs/tela-monitor.png)

---

## O problema que ele resolve

O botão **Solo** do Logic é um *solo-in-place*: ele cala todos os outros canais **na saída principal**. Num culto ou evento transmitido ao vivo, apertar Solo para conferir um microfone corta o som da transmissão.

Nas mesas de som isso não acontece, porque existe o **PFL** (*pre-fader listen*). O canal vai só para o fone do operador e a saída principal continua igual.

O Logic não tem PFL, e o **PFL Solo** preenche essa falta.

## O que ele faz

- **Liga e desliga pelo próprio mixer.** O botão de liga/desliga do insert é o botão de PFL: insert ligado, canal em PFL; desligado, sem PFL. Não precisa abrir nenhuma janela.
- **Pega o sinal pré-fader e pós-plugins.** Você ouve o canal com EQ, compressor e o resto já aplicados, mas antes do fader. Dá para ouvir até um canal com o fader fechado.
- **Ouve vários canais ao mesmo tempo.** Eles somam e chegam **alinhados entre si na amostra**, pelo relógio do próprio Logic.
- **Funciona ao vivo e na pós.** Serve tanto nas entradas monitoradas quanto nas pistas gravadas, durante a reprodução.
- **Não mexe na saída principal.** O plugin do canal deixa o áudio passar intacto e sem latência. Só o aux de monitor muda.
- **Cala o programa no fone.** Enquanto houver PFL, o que normalmente chega no aux de monitor fica mudo, como numa mesa. Dá para ajustar.

## Como funciona

São duas funções no mesmo plugin, escolhidas no topo da janela, e um aux de monitor que você cria no Logic:

```
Canal (entrada ao vivo ou pista gravada)
  [EQ] [Compressor] ... [PFL Solo · Canal] ──► fader ──► buses ──► LIVE ──► transmissão (não muda nada)
                              │                                     │
                              │ cópia do sinal (pré-fader)           │ envio (Send) ativo, 0 dB
                              ▼                                     ▼
Aux de monitor (MON) ◄──────────────────────────────────────────────┘
  [PFL Solo · Monitor] ──► saída do fone do operador
        • sem nenhum canal em PFL: toca o que chega no MON (a LIVE)
        • com canal em PFL:        toca só os canais em PFL
```

- **Aux de monitor (MON):** um aux que você cria, que **recebe a LIVE por um envio** e sai no fone do operador. Sem ele o PFL não tem por onde sair.
- **Monitor:** a função do PFL Solo que fica **no aux de monitor**. Só um por projeto.
- **Canal:** a função do PFL Solo que fica no **último insert** de cada canal que você quer poder ouvir.

## Instalação

1. Baixe o arquivo **`PFL-Solo-x.y.z.pkg`** na [página de Releases](https://github.com/tiadbelemitapevi/pfl-solo/releases/latest).
2. **Feche o Logic Pro.**
3. Abra o `.pkg` e siga as telas. O instalador pede a senha do Mac.
4. Se o macOS disser que não pode abrir porque o desenvolvedor não foi identificado, abra **Ajustes do Sistema › Privacidade e Segurança**. Role até o aviso do PFL Solo, clique em **Abrir Mesmo Assim** e abra o `.pkg` de novo.
5. Abra o Logic. O plugin aparece em **Audio Units › Keneth › PFL Solo**.

O instalador coloca o plugin em `/Library/Audio/Plug-Ins/Components`. Se houver uma cópia antiga na pasta do usuário, ele a remove.

**Requisitos:** macOS 11 ou mais novo, Mac com Apple Silicon ou Intel, e Logic Pro.

## Como montar (siga nesta ordem)

> **Importante:** o PFL precisa de um caminho até o fone. Por isso, **primeiro** você cria o aux de monitor e manda a LIVE para ele. **Só depois** coloca o PFL Solo no aux de monitor e nas trilhas. Se pular os passos 1 e 2, o PFL fica mudo.

### Passo 1 — Crie o aux de monitoramento

1. No canal da **LIVE** (o aux ou bus onde a mixagem da transmissão se soma), clique num slot de **envio (Send)** vazio e escolha um **Bus** livre, por exemplo **Bus 3**. O Logic cria um **aux novo** recebendo esse bus.
2. Dê um nome claro a esse aux, por exemplo **MON**.
3. Na **saída (Output)** do aux MON, escolha a saída que vai para o **fone do operador** (no template da igreja: **Saída 81-82**).

Se você já tem um aux que vai para o fone, pode usar ele: só confira o passo 2.

### Passo 2 — Mande a LIVE para o aux de monitor

1. O envio da LIVE para o bus do MON tem que estar **ativo** (não pode ficar cinza/desligado) e em **0 dB**.
2. Deixe o aux MON **sem mute**, com o fader no nível de fone que você usa.
3. **Confira antes de seguir:** ainda sem plugin nenhum, o fone tem que tocar a LIVE. Se não tocar, o PFL também não vai tocar.

Por que isso é obrigatório: o Monitor só toca alguma coisa se o Logic estiver processando o aux de monitor, e o Logic só processa um aux que está recebendo sinal e não está mutado. Além disso, sem nenhum PFL ligado, o que você quer ouvir no fone é justamente a LIVE.

### Passo 3 — PFL Solo no aux de monitor

1. Num insert do aux MON, coloque o **PFL Solo** e escolha a função **Monitor** no topo da janela.
2. A janela deve mostrar **"Sem PFL: tocando o programa"**, sem aviso laranja. Se aparecer um aviso dizendo que o aux não está sendo processado ou que não está chegando nada, volte ao passo 2.

Use **um** Monitor por projeto.

### Passo 4 — PFL Solo nas trilhas

- **Onde colocar:** em cada canal que você quer poder ouvir, ponha o **PFL Solo no último slot de insert**. Para canal mono, use a versão Mono; para estéreo, a Estéreo.
- **Função:** deixe em **Canal**, que já é o padrão. A janela do canal mostra **"Monitor conectado"** quando o passo 3 está feito.
- **Deixe desligado.** Desligado é o estado normal: sem PFL.
- **Nome:** vem do nome do canal no Logic. Se quiser outro nome na janela do Monitor, digite na janela do plugin.

| Plugin ligado (canal em PFL) | Plugin desligado (sem PFL) |
|---|---|
| ![](docs/tela-canal-ligado.png) | ![](docs/tela-canal-desligado.png) |

### Passo 5 — Salve no template

Salve o projeto (ou **Salvar como Modelo**) com todos os PFL Solo dos canais **desligados**. O Logic salva o estado do insert; um que ficar ligado abre o projeto já em PFL.

## No dia a dia

- **Para ouvir um canal:** passe o mouse no slot do PFL Solo desse canal e clique no botão de **liga/desliga** que aparece à esquerda.
- **Para sair do PFL:** desligue de novo.
- **Vários ligados:** somam.
- **Quais estão em PFL:** o mixer mostra, porque o slot ligado fica aceso.

### A janela do Monitor (opcional)

Você não precisa dela no dia a dia, mas ela ajuda a conferir:

- **Lista de canais:** todos os que têm PFL Solo, com os que estão em PFL em laranja e o nível de cada um.
- **Volume do PFL:** ganho do que está em PFL.
- **Programa durante o PFL:** quanto do que chega no MON continua tocando enquanto houver PFL. O padrão é mudo.
- **Linha de status:**
  - quantos canais existem;
  - o atraso do PFL no fone;
  - a sincronia. O normal é "**exata (relógio do Logic, amostras)**".
- **Diferença de relógio:** canais alinhados entre si mostram o mesmo número.
- **Avisos de montagem (em laranja):** aparecem se o aux de monitor não está sendo processado pelo Logic ou se não está chegando nada nele. Nos dois casos, confira os passos 1 e 2.

## Usando junto com a Compensação Automática

Os dois plugins foram feitos para o mesmo template e não atrapalham um ao outro:

- **No mesmo canal:** [Compensação Automática](https://github.com/tiadbelemitapevi/compensacao-automatica) no **1º insert**, PFL Solo no **último**. O PFL ouve o canal já com os plugins e o alinhamento.
- **Antes de medir a latência, desligue os PFL.** A medição solta um ruído de teste em cada canal; um canal em PFL leva esse ruído para o fone.

## Ao vivo e na pós

O PFL funciona sempre que o Logic **está processando** o canal:

- **Ao vivo:** canais com **monitoração de entrada (I)** ligada ou **armados para gravar (R)**.
- **Na pós (mixando o que foi gravado):** pistas com áudio, **durante a reprodução**.
- **Transporte parado, sem monitoração:** o Logic não processa o canal, então não há nada para ouvir no PFL.

> **Importante, principalmente na pós:** o Logic deixa de processar um aux que está **mutado** ou sem nenhum sinal chegando. Nesse caso o Monitor não roda e o PFL fica mudo. Por isso os passos 1 e 2 (aux de monitor recebendo a LIVE, sem mute) são obrigatórios. A janela do Monitor avisa quando isso acontece.

## Perguntas frequentes

**Tem atraso no fone?**
Sim, um pouco: cerca de um bloco do buffer de áudio mais uma folga. Com buffer de 1024 fica em ~27 ms; de 256, ~8 ms; de 128, ~5 ms. Na reprodução o Logic usa blocos maiores, e o atraso pode ser um pouco maior. Isso vale **só para o fone**: a transmissão não ganha atraso nenhum.

**Atrapalha a transmissão ou a gravação?**
Não. O plugin do canal deixa o áudio passar sem nenhuma alteração. Só o aux de monitor muda o que toca.

**Dá para fazer AFL (pós-fader)?**
Não. Um plugin não tem acesso à posição do fader do Logic.

**Funciona em canal mono e estéreo?**
Sim. O canal mono toca nos dois lados do fone.

**Quantos canais?**
Até 128.

**Liguei o PFL e não ouço nada. E agora?**
Quase sempre é o aux de monitor: confira se a LIVE está sendo enviada para ele (envio ativo, em 0 dB), se ele não está mutado e se a saída dele é a do fone. Abra a janela do PFL Solo do aux: ela avisa se o aux não está sendo processado ou se não está chegando nada.

**E se eu tiver dois Monitores no projeto?**
Funciona, mas a janela avisa. O normal é um só, no aux do fone.

**Gasta processamento?**
Muito pouco: é só uma cópia do áudio.

**Como desinstalar?**
Feche o Logic e apague `/Library/Audio/Plug-Ins/Components/PFL Solo.component`.

## Testado no Logic Pro

Testes feitos em dezembro de 2026, num Mac com Apple Silicon e buffer de 1024:

- **Ao vivo:** duas entradas e um aux com tom de teste em PFL. Ligar e desligar pelo insert funcionou. Com o fader do canal em −∞, o tom chegou ao Monitor a −12 dB, porque o PFL é pré-fader. Os três canais ficaram alinhados entre si, com a mesma diferença de relógio.
- **Na pós (reprodução de uma pista gravada):** o PFL tocou o canal a −12 dB com o programa mudo. Desligando, voltou o programa. A sincronia ficou exata.

## Limitações conhecidas

- O canal, e também o aux de monitor, precisa estar sendo processado pelo Logic. Veja "Como montar" (passos 1 e 2) e "Ao vivo e na pós".
- Ligar e desligar tem um fade curto, de poucos milissegundos, para não estalar.
- Em hosts que não informam o relógio, a sincronia entre canais fica aproximada. O Logic informa.
- O instalador não é assinado pela Apple. Por isso o macOS pode pedir a liberação descrita na instalação.

---

## Para quem for mexer no código

- **`Source/PflCore.h`:** o núcleo. Tem o registro compartilhado entre as instâncias, os buffers de cada canal e a mixagem e o alinhamento do Monitor. Não depende do JUCE.
- **`Source/PluginProcessor.*` e `Source/PluginEditor.*`:** o plugin e a interface, em JUCE 8.
- **`ci/patch_juce.py`:** um pequeno patch no wrapper AU do JUCE. Ele passa para o plugin o carimbo de tempo de cada bloco, que é o relógio de amostras do Logic.
- **`tests/`:** testes do núcleo e do plugin inteiro. Simulam o Logic com processamento em ordem aleatória, desligar e religar, reprodução em rajadas e saltos de posição.
- **`.github/workflows/build-mac.yml`:** compila em um Mac do GitHub, em versão Universal, valida com `auval` e gera o `.pkg`. Publica a Release com o instalador quando o commit pede (`[release]`) ou com uma tag `v*`.
- **`build_mac.sh`:** compila no próprio Mac. Precisa das Command Line Tools e do CMake.

Veja também: [Compensação Automática](https://github.com/tiadbelemitapevi/compensacao-automatica), que alinha a latência de todos os canais com um clique.

Feito com [JUCE](https://juce.com).
