# GaiaVoyage — banc d'essai et sonde pour Mac OS 9 (PowerPC), chaîne Retro68 :
#   mkdir construction && cd construction
#   cmake .. -DCMAKE_TOOLCHAIN_FILE=<Retro68-build>/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
#            -DGAIAPETIT=<GaiaPetit.bin fait par Outils/preparer_petit.py>
#   make        -> GaiaBanc.bin, GaiaSonde.bin (MacBinary), .dsk (images disque), .APPL
#   la sonde contient aussi du code 68k (m68k-apple-macos-gcc, à côté du compilateur PowerPC dans la chaîne)
cmake_minimum_required(VERSION 3.10)
project(GaiaBanc C)

# 0.13 : le catalogue réduit va dans l'application (ressource 'GVdt' 128, lue par banc.r dans ce dossier)
set(GAIAPETIT "${CMAKE_CURRENT_SOURCE_DIR}/../GaiaPetit.bin" CACHE FILEPATH "catalogue réduit (Outils/preparer_petit.py)")
configure_file(${GAIAPETIT} ${CMAKE_CURRENT_BINARY_DIR}/GaiaPetit.dat COPYONLY)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/../Monde.bin ${CMAKE_CURRENT_BINARY_DIR}/Monde.dat COPYONLY)     # r32

add_application(GaiaBanc
    main_mac9.c
    commun_mac9.c
    ../maths.c
    ../noyau.c
    ../banc.c
    banc.r
    CREATOR "GVyg")
target_compile_options(GaiaBanc PRIVATE -O2 -ffunction-sections -Wno-multichar)
set_target_properties(GaiaBanc PROPERTIES LINK_FLAGS "-Wl,-gc-sections")

# AltiVec : mesuré seulement si le processeur l'a ; ALTIVEC=OFF si le compilateur le refuse
option(ALTIVEC "mesure du calcul vectoriel AltiVec" ON)
if(ALTIVEC)
    target_sources(GaiaBanc PRIVATE vecteurs_altivec.c)
    set_source_files_properties(vecteurs_altivec.c PROPERTIES COMPILE_OPTIONS "-maltivec;-mvrsave;-Wa,-maltivec")
    target_compile_definitions(GaiaBanc PRIVATE AVEC_ALTIVEC)
endif()

# ---- 0.13 : la sonde (plein écran, essais pendant l'animation, journal). Code 68k : deux petites fonctions compilées
# pour le 68020 et rangées telles quelles (ressources 'GV68' 128 et 129), appelées par le Mixed Mode.
get_filename_component(R68BIN "${CMAKE_C_COMPILER}" DIRECTORY)
set(M68K_GCC "${R68BIN}/m68k-apple-macos-gcc")
set(M68K_OBJCOPY "${R68BIN}/m68k-apple-macos-objcopy")
foreach(f crc68k inc68k mm68k trap68k auto68k)
    add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${f}.bin
        COMMAND ${M68K_GCC} -O2 -m68020 -msoft-float -fomit-frame-pointer -ffreestanding -fno-builtin -c ${CMAKE_CURRENT_SOURCE_DIR}/${f}.c -o ${f}.o
        COMMAND ${M68K_OBJCOPY} -O binary -j .text ${f}.o ${f}.bin
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${f}.c
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endforeach()
add_custom_target(code68k DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/crc68k.bin ${CMAKE_CURRENT_BINARY_DIR}/inc68k.bin
    ${CMAKE_CURRENT_BINARY_DIR}/mm68k.bin ${CMAKE_CURRENT_BINARY_DIR}/trap68k.bin ${CMAKE_CURRENT_BINARY_DIR}/auto68k.bin)

# r27 : les cas de la Sonde 1.4 de SSS (21 684 cas, suite fixe) : fabriqués ici par son gen_cases.py
find_program(PYTHON3 python3)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/cases_data.c
    COMMAND ${PYTHON3} -I ${CMAKE_CURRENT_SOURCE_DIR}/sss/gen_cases.py ${CMAKE_CURRENT_BINARY_DIR}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/sss/gen_cases.py ${CMAKE_CURRENT_SOURCE_DIR}/sss/ppcenc.py
    COMMENT "Cas de la Sonde 1.4 (gen_cases.py)")
set_source_files_properties(sss/probe_core.c ${CMAKE_CURRENT_BINARY_DIR}/cases_data.c essai_sonde_sss.c PROPERTIES
    COMPILE_OPTIONS "-O2;-ffp-contract=off;-I${CMAKE_CURRENT_SOURCE_DIR}/sss")
set_source_files_properties(essai_ravecheck.c PROPERTIES COMPILE_OPTIONS "-Wno-multichar;-Wno-unused-function")

add_application(GaiaSonde
    main_sonde_mac9.c
    commun_mac9.c
    essais_altivec.c
    banc_sss.c
    essai_monde.c
    essai_niveau.c
    essai_rave.c
    visuel_rave.c
    essai_ravecheck.c
    composants.c
    essayer.c
    essai_sonde_sss.c
    sss/probe_core.c
    ${CMAKE_CURRENT_BINARY_DIR}/cases_data.c
    instructions.c
    ../image_ps.c
    ../maths.c
    ../noyau.c
    ../monde.c
    ../sonde.c
    sonde.r
    CREATOR "GVsn")
add_dependencies(GaiaSonde code68k)
target_link_libraries(GaiaSonde MenusLib ThreadsLib)
target_compile_options(GaiaSonde PRIVATE -O2 -ffunction-sections -Wno-multichar)
set_target_properties(GaiaSonde PROPERTIES LINK_FLAGS "-Wl,-gc-sections")
# 0.18 : pas de vectorisation automatique non plus : elle rangeait des constantes vectorielles dans le code, que Mac OS 9
# charge à 12 modulo 16 (lvx les lisait décalées)
set_source_files_properties(essais_altivec.c PROPERTIES COMPILE_OPTIONS "-maltivec;-mvrsave;-Wa,-maltivec;-fno-tree-vectorize")
# 0.15 : banc pour ShapeShiftShaver ; pas de vectorisation automatique (des tâches tournent sous interruption)
set_source_files_properties(banc_sss.c instructions.c PROPERTIES COMPILE_OPTIONS "-maltivec;-mvrsave;-Wa,-maltivec;-fno-tree-vectorize")
# r26 : le noyau de l'animation (noyau.c) sans multiplication-addition fusionnée (fmadds). Journaux du 19 et du
# 20 déc. : sous SSS, sur les processeurs Intel sans FMA (Xeon E5 v2, Core i7-3720QM), fmadds prend 35 ns contre 5
# pour fmuls et autant pour fadds (0,15 fois le vrai G4) ; le choix des feuilles, la projection des étoiles et le
# fond du ciel en sont faits. Coût sur un vrai G4 : une instruction de plus par produit-somme (quelques %). Les
# bancs et les empreintes (sonde.c, banc_sss.c, instructions.c) ne changent pas : ils mesurent toujours fmadd.
set_source_files_properties(../noyau.c ../monde.c PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")

# ---- La Théière (ORCHESTRE 004) : moteurs RAVE et images par seconde ; rien du noyau de Gaia
add_application(Theiere
    theiere.c
    ../maths.c
    theiere.r
    CREATOR "GVth")
target_compile_options(Theiere PRIVATE -O2 -ffunction-sections -Wno-multichar)
set_target_properties(Theiere PROPERTIES LINK_FLAGS "-Wl,-gc-sections")
