# Les MÊMES essais que sur le poste (test/plugin), mais leur oic_plugin_entry est celui du pilote chargé.
# La colle de l'Ambient 6 n'est compilée que pour son calcul des lux, sous un autre nom d'entrée.
set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../../..")
set(GLUE "${ROOT}/clicks/ambient6-click.c")
idf_component_register(SRCS main.c ambient6.c oledc.c "${GLUE}" "${ROOT}/plugin/mikrosdk/mikrosdk.c" "${OIC_VENDOR}/src/ambient6.c"
                       INCLUDE_DIRS "${ROOT}/plugin/mikrosdk" "${ROOT}/clicks" "${OIC_VENDOR}/include"
                       PRIV_REQUIRES openisnoclick spi_flash)
set_source_files_properties("${GLUE}" PROPERTIES COMPILE_OPTIONS "-Doic_plugin_entry=glue_entry;-include;preinit.h;-DPREINIT_SUPPORTED")
set_source_files_properties("${ROOT}/plugin/mikrosdk/mikrosdk.c" PROPERTIES COMPILE_OPTIONS "-include;preinit.h")
set_source_files_properties("${OIC_VENDOR}/src/ambient6.c" PROPERTIES COMPILE_OPTIONS "-include;preinit.h;-DPREINIT_SUPPORTED;-w")
