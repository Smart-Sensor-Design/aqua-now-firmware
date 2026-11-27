# Lógica pura da estação, sem dependência do ESP-IDF (testada no PC por
# firmware/tests/host/run.sh). Vazio de fontes na Task 1: só o cabeçalho de pinos.
file(GLOB AQN_CORE_SRCS "${CMAKE_CURRENT_LIST_DIR}/src/*.c")

idf_component_register(
    SRCS ${AQN_CORE_SRCS}
    INCLUDE_DIRS "include")
