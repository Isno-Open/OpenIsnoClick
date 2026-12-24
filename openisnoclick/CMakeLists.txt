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
    # La clef publique des pilotes. OIC_PUBLIC_KEY_PEM (les essais) remplace celle du dépôt.
    idf_build_get_property(key OIC_PUBLIC_KEY_PEM)
    if(NOT key)
        set(key "${OIC_ROOT}/plugin/signing_key.pub.pem")
    endif()
    execute_process(COMMAND ${python} -B "${OIC_ROOT}/tools/sign_plugin.py" header "${key}" "${OIC_GEN_DIR}/oic_key.h" RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
        message(FATAL_ERROR "OpenIsnoClick : clef publique illisible (${key})")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${key}")
    file(GLOB declared CONFIGURE_DEPENDS "${OIC_ROOT}/schema/*" "${OIC_ROOT}/tools/*.py")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${entities}" "${board}" ${declared})
endif()
idf_component_register(SRCS "src/oic_runtime.c" "src/oic_index.c" "src/oic_store.c" "src/oic_loader.c" "src/oic_https.c" "src/oic_ha.c" "src/oic_service.c" "src/oic_clickid.c" "src/oic_wire.c"
                       INCLUDE_DIRS "include" "../plugin" "${OIC_GEN_DIR}"
                       REQUIRES spi_flash
                       PRIV_REQUIRES nvs_flash esp_driver_i2c esp_driver_spi esp_driver_gpio esp_driver_ledc esp_timer esp_http_client app_update bootloader_support hal esp_mm mbedtls)
