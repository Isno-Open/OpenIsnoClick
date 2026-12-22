# OpenIsnoClick, en composant ESP-IDF. Le firmware hôte dit où sont ses entités et sa carte, avant project() :
#     idf_build_set_property(OIC_ENTITIES "<chemin>/entities.yaml")
#     idf_build_set_property(OIC_BOARD    "<chemin>/boards/<carte>.json")
# oic.h en est engendré à la configuration, dans le dossier de construction. Une déclaration fausse arrête tout.
set(OIC_GEN_DIR "${CMAKE_BINARY_DIR}/oic")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    idf_build_get_property(entities OIC_ENTITIES)
    idf_build_get_property(board OIC_BOARD)
    idf_build_get_property(python PYTHON)
    if(NOT entities OR NOT board)
        message(FATAL_ERROR "OpenIsnoClick : OIC_ENTITIES et OIC_BOARD ne sont pas donnés (voir openisnoclick/CMakeLists.txt)")
    endif()
    set(OIC_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
    execute_process(COMMAND ${python} -B "${OIC_ROOT}/tools/gen_click.py" c "${entities}" "${board}" "${OIC_GEN_DIR}/oic.h"
                    RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
        message(FATAL_ERROR "OpenIsnoClick a refusé une déclaration")
    endif()
    # CONFIGURE_DEPENDS : une Click ajoutée relance la configuration, comme une Click modifiée.
    file(GLOB declared CONFIGURE_DEPENDS "${OIC_ROOT}/clicks/*.yaml" "${OIC_ROOT}/schema/*" "${OIC_ROOT}/tools/*.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${entities}" "${board}" ${declared})
endif()
idf_component_register(SRCS "src/oic_runtime.c" "src/drivers.c" "src/veml7700.c"
                       INCLUDE_DIRS "include" "${OIC_GEN_DIR}"
                       PRIV_REQUIRES esp_driver_i2c)
