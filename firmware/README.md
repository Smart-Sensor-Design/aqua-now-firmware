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
