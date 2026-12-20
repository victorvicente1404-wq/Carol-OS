# Carol-OS

Firmware próprio para a placa **ESP32-2432S028R / CYD 2.8" (CYDDualUSB)**.

O projeto está sendo desenvolvido em C++ com Arduino framework, priorizando baixo uso de RAM, módulos independentes e armazenamento de recursos no cartão microSD.

## Estado atual

- [x] Display ILI9341 inicializado com TFT_eSPI.
- [x] Orientação landscape configurada.
- [x] Wi-Fi/NTP preparado (credenciais configuradas localmente).
- [x] Cartão microSD inicializado por SPI.
- [x] Estrutura `/CarolOS/Apps`, `/CarolOS/Assets` e `/CarolOS/Data`.
- [x] Gerenciador de arquivos desenha o conteúdo do diretório atual.
- [ ] Touchscreen integrado ao gerenciador de arquivos.
- [ ] Calibração e navegação por toque.

**Importante:** o touchscreen ainda está em teste isolado. O controlador XPT2046 usa os pinos SPI 25/32/39, enquanto o cartão SD usa 18/23/19. No ESP32 clássico, ambos dependem do mesmo periférico SPI geral (VSPI), então não devem ser inicializados como dois barramentos independentes simultâneos sem uma estratégia de compartilhamento/remapeamento. Por isso, o teste de touch está separado em `tests/TouchTest/` e não interfere no firmware principal.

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
- XPT2046_Touchscreen by Paul Stoffregen (somente para o teste isolado)

As bibliotecas SPI, SD, WiFi e time fazem parte do pacote ESP32/Arduino.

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

Abrir `tests/TouchTest/TouchTest.ino` como um sketch separado. Esse teste usa o VSPI remapeado para os pinos do XPT2046 e **não deve ser executado junto com a inicialização do cartão SD**.

## Estrutura do cartão SD

Na primeira inicialização, o firmware cria:

```text
/CarolOS
  /Apps
  /Assets
  /Data
```
