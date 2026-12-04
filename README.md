# PFL Solo — o PFL da mesa de som, no Logic Pro

**PFL Solo** é um plugin Audio Unit para macOS que traz para o Logic Pro o botão **PFL** das mesas de som. Com ele você ouve um ou mais canais sozinhos no fone, **sem mudar nada no que sai para a transmissão ou para a gravação**.

**[⬇️ Baixar o instalador (página de Releases)](https://github.com/tiadbelemitapevi/pfl-solo/releases/latest)**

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

São duas funções no mesmo plugin, escolhidas no topo da janela:

```
Canal (entrada ao vivo ou pista gravada)
  [EQ] [Compressor] ... [PFL Solo · Canal] ──► fader ──► buses / LIVE  (não muda nada)
                              │
                              │ cópia do sinal (pré-fader)
                              ▼
Aux de monitor (MON)
  ... [PFL Solo · Monitor] ──► saída do fone do operador
        • sem nenhum canal em PFL: toca o que chega no MON
        • com canal em PFL:        toca só os canais em PFL
```

- **Canal:** fica no **último insert** de cada canal que você quer poder ouvir em PFL.
- **Monitor:** fica no **aux de monitor**, aquele que vai para o fone. Só um por projeto.

## Instalação

1. Baixe o arquivo **`PFL-Solo-x.y.z.pkg`** na [página de Releases](https://github.com/tiadbelemitapevi/pfl-solo/releases/latest).
2. **Feche o Logic Pro.**
3. Abra o `.pkg` e siga as telas. O instalador pede a senha do Mac.
4. Se o macOS disser que não pode abrir porque o desenvolvedor não foi identificado, abra **Ajustes do Sistema › Privacidade e Segurança**. Role até o aviso do PFL Solo, clique em **Abrir Mesmo Assim** e abra o `.pkg` de novo.
5. Abra o Logic. O plugin aparece em **Audio Units › Keneth › PFL Solo**.

O instalador coloca o plugin em `/Library/Audio/Plug-Ins/Components`. Se houver uma cópia antiga na pasta do usuário, ele a remove.

**Requisitos:** macOS 11 ou mais novo, Mac com Apple Silicon ou Intel, e Logic Pro.

## Como usar

### 1. Nos canais

- **Onde colocar:** em cada canal que você quer poder ouvir, ponha o **PFL Solo no último slot de insert**. Para canal mono, use a versão Mono; para estéreo, a Estéreo.
- **Função:** deixe em **Canal**, que já é o padrão.
- **Deixe desligado.** Desligado é o estado normal: sem PFL.
- **Nome:** vem do nome do canal no Logic. Se quiser outro nome na janela do Monitor, digite na janela do plugin.

> **Dica:** faça isso uma vez no seu template e salve com todos os PFL Solo **desligados**. O Logic salva o estado do insert; um que ficar ligado abre o projeto já em PFL.

| Plugin ligado (canal em PFL) | Plugin desligado (sem PFL) |
|---|---|
| ![](docs/tela-canal-ligado.png) | ![](docs/tela-canal-desligado.png) |

### 2. No aux de monitor (MON)

- **Onde colocar:** ponha um PFL Solo no aux que vai para o fone do operador e escolha a função **Monitor**.
- **Sem PFL:** o aux continua tocando o que já chega nele (por exemplo, o LIVE).
- **Com algum canal em PFL:** ele toca só esses canais.

### 3. No dia a dia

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

## Ao vivo e na pós

O PFL funciona sempre que o Logic **está processando** o canal:

- **Ao vivo:** canais com **monitoração de entrada (I)** ligada ou **armados para gravar (R)**.
- **Na pós (mixando o que foi gravado):** pistas com áudio, **durante a reprodução**.
- **Transporte parado, sem monitoração:** o Logic não processa o canal, então não há nada para ouvir no PFL.

> **Importante para a pós:** na reprodução, o Logic também deixa de processar um canal que não está recebendo nada. Isso vale para o aux de monitor que estiver **mutado** ou sem nenhum sinal chegando. Nesse caso o Monitor não roda e o PFL fica mudo. Deixe o MON recebendo o programa (por exemplo, o LIVE) e sem mute. Isso também é o que você quer ouvir quando não há PFL.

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

- O canal, e também o aux de monitor, precisa estar sendo processado pelo Logic. Veja "Ao vivo e na pós".
- Ligar e desligar tem um fade curto, de poucos milissegundos, para não estalar.
- Em hosts que não informam o relógio, a sincronia entre canais fica aproximada. O Logic informa.
- O instalador não é assinado pela Apple. Por isso o macOS pode pedir a liberação descrita na instalação.

---

## Para quem for mexer no código

- **`Source/PflCore.h`:** o núcleo. Tem o registro compartilhado entre as instâncias, os buffers de cada canal e a mixagem e o alinhamento do Monitor. Não depende do JUCE.
- **`Source/PluginProcessor.*` e `Source/PluginEditor.*`:** o plugin e a interface, em JUCE 8.
- **`ci/patch_juce.py`:** um pequeno patch no wrapper AU do JUCE. Ele passa para o plugin o carimbo de tempo de cada bloco, que é o relógio de amostras do Logic.
- **`tests/`:** testes do núcleo e do plugin inteiro. Simulam o Logic com processamento em ordem aleatória, desligar e religar, reprodução em rajadas e saltos de posição.
- **`.github/workflows/build-mac.yml`:** compila em um Mac do GitHub, em versão Universal, valida com `auval` e gera o `.pkg`. Quando a versão no `CMakeLists.txt` muda, também publica a Release com o instalador.
- **`build_mac.sh`:** compila no próprio Mac. Precisa das Command Line Tools e do CMake.

Feito com [JUCE](https://juce.com).
