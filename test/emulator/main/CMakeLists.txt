# Les MÊMES essais que sur le poste (test/plugin), pour chaque Click de OIC_CLICKS (posé par run.sh), mais leur
# oic_plugin_entry est celui du pilote chargé depuis la flash. La colle et le pilote officiel ne sont liés que pour
# les calculs que l'essai appelle directement, sous un autre nom d'entrée.
set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../../..")
idf_component_register(SRCS main.c "${ROOT}/plugin/mikrosdk/mikrosdk.c" INCLUDE_DIRS . "${ROOT}/plugin/mikrosdk"
                       PRIV_REQUIRES openisnoclick spi_flash esp_driver_spi)
# L'émulateur ne termine jamais un envoi SPI : __wrap_spi_device_transmit (main.c) le fait à sa place.
target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=spi_device_transmit")
set_source_files_properties("${ROOT}/plugin/mikrosdk/mikrosdk.c" PROPERTIES COMPILE_OPTIONS "-include;preinit.h")
if(CMAKE_BUILD_EARLY_EXPANSION)
  return()
endif()
string(REPLACE "," ";" clicks "${OIC_CLICKS}")
set(table "")
set(n 0)
foreach(id IN LISTS clicks)
  execute_process(COMMAND python "${ROOT}/tools/build_plugin.py" files "${id}" "${OIC_WORK}"
                  OUTPUT_VARIABLE files OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  string(REPLACE "\n" ";" files "${files}")
  list(GET files 0 vendor)
  list(GET files 1 glue)
  list(GET files 2 source)
  file(GLOB official "${vendor}/src/*.c")
  set(essay "${CMAKE_CURRENT_BINARY_DIR}/${id}.c")
  file(CONFIGURE OUTPUT "${essay}" CONTENT "#define main click_main_${n}\n#define oic_plugin_entry click_loaded_${n}\n#include \"${source}\"\n")
  # Une bibliothèque par Click : ses en-têtes ne se mêlent pas à ceux des autres.
  add_library(click_${n} STATIC "${essay}" "${glue}" ${official})
  target_include_directories(click_${n} PRIVATE "${ROOT}/plugin/mikrosdk" "${ROOT}/clicks" "${vendor}/include")
  target_link_libraries(click_${n} PRIVATE idf::openisnoclick)
  set_source_files_properties("${glue}" PROPERTIES COMPILE_OPTIONS "-Doic_plugin_entry=glue_entry_${n};-include;preinit.h;-DPREINIT_SUPPORTED")
  set_source_files_properties(${official} PROPERTIES COMPILE_OPTIONS "-include;preinit.h;-DPREINIT_SUPPORTED;-w")
  target_link_libraries(${COMPONENT_LIB} PRIVATE click_${n})
  target_link_libraries(click_${n} PRIVATE ${COMPONENT_LIB})
  string(APPEND table "CLICK(${n}, \"${id}\")\n")
  math(EXPR n "${n} + 1")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/clicks.inc" CONTENT "${table}")
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
