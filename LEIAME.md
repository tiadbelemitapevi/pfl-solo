# PFL Solo — PFL para o Logic Pro

Um plugin só (Audio Unit), com duas funções escolhidas no topo da janela:

- **Canal**: vai no **último slot de insert** de cada canal. Não mexe no áudio do
  canal. **Plugin ligado = canal em PFL. Plugin desligado = sem PFL.** O PFL é o
  próprio botão de liga/desliga do insert no mixer; não precisa abrir janela.
- **Monitor**: vai no **aux MON** (Bus 3 → saídas 81-82). Sem nenhum canal em
  PFL, deixa passar o que chega no MON. Com PFL, toca só os canais em PFL.

O LIVE (programa da transmissão) nunca é afetado.

## Instalar

Precisa das Command Line Tools da Apple (`xcode-select --install`) e do CMake.

```
cd pfl-solo
bash build_mac.sh
```

O script baixa o JUCE 8.0.4 (se não tiver), compila, instala em
`~/Library/Audio/Plug-Ins/Components` e valida com o `auval`. No Logic, o plugin
aparece em **Audio Units > Keneth > PFL Solo**.

## Usar

1. Em cada canal que você quer poder ouvir em PFL: PFL Solo no último insert
   (função **Canal**, que é o padrão) e **deixe desligado**.
2. No aux MON: PFL Solo com a função **Monitor** (ligado).
3. Para ouvir um canal: passe o mouse no slot do PFL Solo desse canal e clique no
   botão de liga/desliga. Ligado = em PFL; desligado de novo = sai do PFL.
   Vários ligados ao mesmo tempo somam.
4. A janela do Monitor é opcional: mostra quais canais estão em PFL (laranja), o
   nível de cada um, e tem o **Volume do PFL** e o **Programa durante o PFL**
   (quanto do que chega no MON continua tocando; padrão: mudo).
5. Ao salvar o template, deixe os PFL Solo dos canais **desligados**: o Logic
   salva o estado do insert, e um que ficar ligado abre já em PFL.

## Detalhes

- **Atraso do PFL**: cerca de 2 blocos de áudio (com buffer de 128: 5,3 ms).
  Só no fone; o programa não é atrasado.
- **Alinhamento**: os canais em PFL saem alinhados entre si usando o relógio do
  Logic. A janela do Monitor mostra "sincronia: relógio do Logic (alinhada)".
- **AFL** (pós-fader) não é possível: plugin não enxerga o fader do Logic.
- Ligar/desligar tem fade de 5 ms (sem clique) e, ao religar, nada do áudio de
  antes é tocado.
- A função (Canal/Monitor) e o nome digitado são salvos no projeto.
- Até 128 canais.
- Ter mais de um Monitor aberto funciona, mas a janela avisa.

## Arquivos

- `Source/PflCore.h`: núcleo (registro compartilhado, buffers, mixagem do Monitor).
- `Source/PluginProcessor.*`, `Source/PluginEditor.*`: plugin e interface.
- `tests/`: testes do núcleo e do plugin inteiro (rodados no Linux).
- `build_mac.sh`: compila, instala e valida no Mac.
