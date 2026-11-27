# Projeto ESP-IDF da estação AquaNow (ESP32-S3).
cmake_minimum_required(VERSION 3.16)

# ---------------------------------------------------------------------------
# Versão da imagem (esp_app_desc_t.version, 32 B).
#
# Monta "<semver>+g<sha7>[.dirty]" a partir de version.txt (a versão semântica,
# fonte da verdade) e do git. É essa string que a estação informa no HELLO.
# Adaptado de ~/flow-ultra/CMakeLists.txt.
#
# Precisa vir ANTES de project(): a IDF só deriva PROJECT_VER do git quando o
# usuário não o definiu.
# ---------------------------------------------------------------------------
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/version.txt")
    file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/version.txt" AQN_SEMVER LIMIT_COUNT 1)
    string(STRIP "${AQN_SEMVER}" AQN_SEMVER)

    # SHA curto de 7. Falha de git (árvore exportada sem .git) não quebra o build.
    execute_process(
        COMMAND git rev-parse --short=7 HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
        OUTPUT_VARIABLE AQN_GIT_SHA
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    if(NOT AQN_GIT_SHA)
        set(AQN_GIT_SHA "0000000")
    endif()

    # O estado da árvore cobre firmware/ inteiro (o aquanow_core fica fora de
    # station/). .vscode/ fica de fora: não entra na imagem.
    execute_process(
        COMMAND git status --porcelain --untracked-files=no -- .. ":(exclude).vscode"
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
        OUTPUT_VARIABLE AQN_GIT_DIRTY
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    if(AQN_GIT_DIRTY STREQUAL "")
        set(PROJECT_VER "${AQN_SEMVER}+g${AQN_GIT_SHA}")
    else()
        set(PROJECT_VER "${AQN_SEMVER}+g${AQN_GIT_SHA}.dirty")
    endif()

    # 31 caracteres úteis no esp_app_desc_t.version (32 - NUL). Um semver longo
    # demais seria truncado em silêncio: trava o build em vez de deixar isso
    # chegar a campo.
    string(LENGTH "${PROJECT_VER}" AQN_VER_LEN)
    if(AQN_VER_LEN GREATER 31)
        message(FATAL_ERROR
            "A versão da imagem \"${PROJECT_VER}\" tem ${AQN_VER_LEN} caracteres; "
            "o máximo em esp_app_desc_t.version é 31. Encurte version.txt.")
    endif()
    message(STATUS "AquaNow estação, versão da imagem: ${PROJECT_VER}")
endif()

# A lógica pura (testada no PC) mora em firmware/components.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(aquanow-station)
