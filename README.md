# Carol-OS

Firmware próprio para a placa **ESP32-2432S028R / CYD 2.8" (CYDDualUSB)**.

O projeto está sendo desenvolvido em C++ com Arduino framework, priorizando baixo uso de RAM, módulos independentes e armazenamento de recursos no cartão microSD.

## Estado atual

- [x] Display ILI9341 inicializado com TFT_eSPI.
- [x] Orientação landscape configurada.
- [x] Wi-Fi/NTP preparado (credenciais configuradas localmente).
- [x] Cartão microSD inicializado por SPI.
- [x] Estrutura `/CarolOS/Apps`, `/CarolOS/Assets` e `/CarolOS/Data`.
- [x] Controlador XPT2046 integrado ao firmware.
- [ ] Calibração das coordenadas de toque.
- [ ] Ações de interface acionadas pelo toque.

**Estado do touch:** o firmware lê o controlador XPT2046 e imprime coordenadas brutas no Serial Monitor ao iniciar um toque. A calibração para converter esses valores em posições da tela e a navegação por toque ainda precisam ser feitas na placa.

## Compartilhamento SPI

O display usa o barramento HSPI nos GPIOs 12/13/14. O SD e o XPT2046 usam o periférico VSPI, mas a placa liga cada dispositivo a grupos diferentes de GPIOs.

Para integrar os dois sem criar dois objetos SPI concorrentes, o firmware usa **um único objeto `SPIClass sharedSPI(VSPI)`** e remapeia seus pinos conforme necessário:

- SD: SCK 18, MISO 19, MOSI 23, CS 5.
- Touch: SCK 25, MISO 39, MOSI 32, CS 33, IRQ 36.

O cartão é montado uma vez com `SD.begin(SD_CS, sharedSPI)`. Durante uma leitura do touch, o código encerra o mapeamento atual do VSPI, remapeia o mesmo host para os pinos do XPT2046, lê o controlador e restaura imediatamente os pinos do SD. O pino IRQ ativo em nível baixo evita remapear o barramento quando não há toque.

**Importante:** essa estratégia é uma integração inicial de desenvolvimento e ainda precisa de validação física com o cartão e a tela funcionando juntos. Não faça operações no cartão enquanto o VSPI estiver remapeado para o touch.

## Hardware conhecido

| Componente | GPIO |
|---|---:|
| TFT MISO | 12 |
| TFT MOSI | 13 |
| TFT SCLK | 14 |
| TFT CS | 15 |
| TFT DC | 2 |
| TFT RST | -1 |
| Backlight | 21 |
| SD CS | 5 |
| SD SCLK | 18 |
| SD MISO | 19 |
| SD MOSI | 23 |
| Touch CS | 33 |
| Touch IRQ | 36 |
| Touch SCLK | 25 |
| Touch MOSI | 32 |
| Touch MISO | 39 |

## Bibliotecas

Instalar pelo Library Manager:

- TFT_eSPI by Bodmer
- XPT2046_Touchscreen by Paul Stoffregen
- As bibliotecas SPI, SD, WiFi e time fazem parte do pacote ESP32/Arduino.

## Configuração TFT_eSPI

O arquivo `User_Setup_Select.h` deve selecionar `User_Setup.h`.

Configuração confirmada para esta placa:

- Driver: `ILI9341_2_DRIVER`
- `TFT_MISO 12`
- `TFT_MOSI 13`
- `TFT_SCLK 14`
- `TFT_CS 15`
- `TFT_DC 2`
- `TFT_RST -1`
- `TFT_BL 21`

O projeto também usa `tft.invertDisplay(true)` e `tft.setRotation(3)`.

Para compatibilidade com o ESP32 Arduino Core 4.0.0, o `User_Setup.h` local contém:

```cpp
#ifndef HSPI_HOST
#define HSPI_HOST SPI2_HOST
#endif

#ifndef VSPI_HOST
#define VSPI_HOST SPI3_HOST
#endif
```

Esse ajuste pertence à configuração local da biblioteca TFT_eSPI; não é necessário copiar o arquivo inteiro da biblioteca para este repositório.

## Wi-Fi

Por segurança, SSID e senha não são versionados. No arquivo `firmware/CarolOS.ino`, configure localmente as variáveis `ssid` e `password`. Não envie credenciais reais ao GitHub.

## Compilar

1. Abrir `firmware/CarolOS.ino` no Arduino IDE.
2. Selecionar a placa ESP32-2432S028R CYD.
3. Selecionar as mesmas opções de flash/partição usadas no desenvolvimento.
4. Instalar as bibliotecas indicadas acima.
5. Verificar e enviar para a placa.

O sketch principal é um snapshot de desenvolvimento. A compilação e o teste físico devem ser confirmados no Arduino IDE com a placa conectada.

## Teste isolado do touch

O sketch `tests/TouchTest/TouchTest.ino` permanece disponível como diagnóstico independente, mas o touch já possui uma rotina de leitura no firmware principal. Use o teste isolado apenas para comparar o funcionamento do controlador, nunca simultaneamente com o firmware principal.

## Estrutura do cartão SD

Na primeira inicialização, o firmware cria:

```text
/CarolOS
  /Apps
  /Assets
  /Data
```
