# Firmware AquaNow

```
components/aquanow_core/   lógica pura em C, sem ESP-IDF (testada no PC)
station/                   projeto ESP-IDF da estação (ESP32-S3)
tests/host/                testes de host
```

## Testes no PC (sem placa, sem ESP-IDF)

```sh
firmware/tests/host/run.sh
```

Imprime `PASS <nome>` ou `FALHA <nome>` por teste e sai com código 1 se algum falhar.

## Compilar a estação

Requer ESP-IDF 5.4 (instalado em `~/esp/esp-idf`).

```sh
# Se o python3 padrão for mais novo que os ambientes do IDF 5.4 (hoje o padrão é
# 3.15 e os ambientes são 3.9, 3.13 e 3.14), use o 3.13 só nesta sessão:
mkdir -p /tmp/aqn-pybin && ln -sf /opt/homebrew/bin/python3.13 /tmp/aqn-pybin/python3
export PATH=/tmp/aqn-pybin:$PATH

. $IDF_PATH/export.sh
cd firmware/station
idf.py set-target esp32s3
idf.py build
```

O log do CMake mostra a versão da imagem (`<semver>+g<sha7>[.dirty]`, a partir de
`station/version.txt`).

## Aquecedor sempre ligado (padrão atual)

A opção `AQN_AQUECEDOR_SEMPRE_LIGADO` (Kconfig, padrão **ligada**) mantém o GPIO7 em nível alto
o tempo todo: sem PID, sem janela de 10 s e **sem corte** por Tmax, leitura inválida ou leitura
vencida. A estação só monitora: temperatura, pH e flags (sobretemperatura, falha do NTC)
seguem calculados e publicados. O desligamento fica por conta de um termostato ou disjuntor
externo. Para voltar ao controle por PID com intertravamentos, desligue a opção
(`idf.py menuconfig`, menu "AquaNow estação"). O núcleo testado no PC tem o mesmo modo
(`aqn_ctrl_t.always_on`).

## Compilar para a bancada

O modo de bancada põe a estação em tipo C, modo setpoint fixo e aquecedor habilitado,
com setpoint e Tmax vindos do Kconfig (`AQN_BENCH_SETPOINT_X10`, `AQN_BENCH_TMAX_X10`).
Use **só com LED ou carga fictícia no AO3400**, nunca com o aquecedor real.

```sh
cd firmware/station
idf.py -B build-bench -D SDKCONFIG=build-bench/sdkconfig \
       -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.bench" build
```

O diretório e o `sdkconfig` separados são necessários: o `SDKCONFIG_DEFAULTS` só vale
quando ainda não existe um `sdkconfig`, então reaproveitar o `build/` não ligaria o
modo de bancada.

## Gravar na placa (ESP-IDF)

Placa: ESP32-S3, flash de 2 MB. O console é a **UART0 (GPIO43/44)**, não a USB nativa (o GPIO19
é saída). Ligue um adaptador USB-serial em TX/RX/GND da UART0 e descubra a porta:

```sh
ls /dev/cu.usb*          # por exemplo /dev/cu.usbserial-0001 (o nome muda de adaptador para adaptador)
```

Em toda sessão de terminal, prepare o ambiente do IDF (o contorno do python3 está em "Compilar a estação"):

```sh
mkdir -p /tmp/aqn-pybin && ln -sf /opt/homebrew/bin/python3.13 /tmp/aqn-pybin/python3
export PATH=/tmp/aqn-pybin:$PATH
. ~/esp/esp-idf/export.sh
cd firmware/station
```

### Versão de bancada com o aquecedor sempre ligado

É a que está no `main`: `AQN_AQUECEDOR_SEMPRE_LIGADO=y` (padrão), GPIO7 em nível alto o tempo todo, a
estação só monitora a temperatura. Use **só com LED, carga fictícia ou aquecedor protegido por termostato
externo**: nenhum intertravamento do firmware desliga o GPIO7 neste modo.

```sh
# 1. compilar (a primeira vez cria build-bench/; nas seguintes só recompila)
idf.py -B build-bench -D SDKCONFIG=build-bench/sdkconfig \
       -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.bench" build

# 2. gravar e abrir o monitor serial (troque a porta pela sua)
idf.py -B build-bench -p /dev/cu.usbserial-0001 flash monitor
```

Sair do monitor: `Ctrl+]`. Só gravar, sem monitor: `idf.py -B build-bench -p PORTA flash`. Só o monitor:
`idf.py -B build-bench -p PORTA monitor`.

Conferir que gravou a versão certa, no log do boot:

- `AQUECEDOR SEMPRE LIGADO: GPIO7 alto o tempo todo, sem PID e sem intertravamento.` (em amarelo, nível WARN);
- nas linhas `T=... duty=1.00 aq=1`, com `aq=1` desde a primeira linha;
- no pino: GPIO7 (gate do AO3400) em 3,3 V, também com a água acima de Tmax. Acima de Tmax o flag `0x10`
  (sobretemperatura) aparece na linha, mas o aquecedor continua ligado.

Se a gravação não começar ("Failed to connect"), ponha a placa em modo de download: segure **BOOT** (GPIO0),
dê um reset (EN) e solte o BOOT, e repita o `flash`. Se o monitor mostrar lixo, confira a taxa (115200) e
se TX/RX não estão trocados.

Sem o `idf.py`, o mesmo com o esptool (os arquivos saem do build, a partir de `firmware/station`):

```sh
python -m esptool --chip esp32s3 -b 460800 --before default_reset --after hard_reset write_flash \
  --flash_mode dio --flash_size 2MB --flash_freq 80m \
  0x0 build-bench/bootloader/bootloader.bin 0x8000 build-bench/partition_table/partition-table.bin \
  0x10000 build-bench/aquanow-station.bin
```

Para voltar ao controle por PID com intertravamentos: `idf.py -B build-bench menuconfig`, menu "AquaNow estação",
desligar "Aquecedor sempre ligado", recompilar e gravar de novo.
