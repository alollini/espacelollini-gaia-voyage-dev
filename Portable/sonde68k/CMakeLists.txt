# Sonde 68k — application 68k pour Mac (System 7.1 à Mac OS 9.2), chaîne Retro68 :
#   cmake <ce dossier> -DCMAKE_TOOLCHAIN_FILE=<toolchain>/m68k-apple-macos/cmake/retro68.toolchain.cmake -DCMAKE_BUILD_TYPE=Release
#   make        -> Sonde68k.bin (MacBinary) ; puis, à la racine du dépôt :
#   python3 Outils/paquet_sonde.py Sonde68k.bin Portable/sonde68k/LISEZMOI_sonde68k.txt 3 Sonde68k-3.sit - "Sonde 68k"
cmake_minimum_required(VERSION 3.10)
project(Sonde68k C)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/cas68k.dat
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/gen_cases.py ${CMAKE_CURRENT_BINARY_DIR}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/gen_cases.py)
# $$read lit à côté du .r : il est recopié là, et daté d'après les cas (sinon une ancienne ressource resterait en place)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/sonde68k.r
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/sonde68k.r ${CMAKE_CURRENT_BINARY_DIR}/sonde68k.r
    COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_CURRENT_BINARY_DIR}/sonde68k.r
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/sonde68k.r ${CMAKE_CURRENT_BINARY_DIR}/cas68k.dat)
add_application(Sonde68k
    sonde68k_mac.c
    coeur68k.c
    vitesse68k.c
    fpu68k.c
    ../mac9/crc68k.c
    ../mac9/commun_mac9.c
    ../noyau.c
    ../maths.c
    ${CMAKE_CURRENT_BINARY_DIR}/sonde68k.r
    CREATOR "GV68")
# -msoft-float : avec -m68020 seul, gcc calcule sur le coprocesseur 68881 ; un 68k émulé par un Power Mac n'en a pas (la
# sonde 1 s'arrêtait dès la première instruction de main, partout). sans_fpu.py refuse la compilation s'il en reste une.
target_compile_options(Sonde68k PRIVATE -O2 -m68020 -ffunction-sections -Wno-multichar)
set_source_files_properties(../mac9/crc68k.c PROPERTIES COMPILE_OPTIONS "-msoft-float;-fomit-frame-pointer;-ffreestanding;-fno-builtin")
set_source_files_properties(sonde68k_mac.c coeur68k.c vitesse68k.c ../mac9/commun_mac9.c ../noyau.c ../maths.c
    PROPERTIES COMPILE_OPTIONS "-msoft-float")          # tout, sauf fpu68k.c : le seul qui a droit au coprocesseur
set_target_properties(Sonde68k PROPERTIES LINK_FLAGS "-Wl,-gc-sections")
add_custom_command(TARGET Sonde68k POST_BUILD
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/essai/sans_fpu.py ${CMAKE_OBJDUMP} $<TARGET_FILE:Sonde68k>.gdb)
