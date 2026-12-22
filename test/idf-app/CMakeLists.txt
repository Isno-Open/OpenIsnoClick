# Compile le composant pour une vraie puce, avec la carte et le firmware fictifs des essais.
cmake_minimum_required(VERSION 3.16)
set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
set(EXTRA_COMPONENT_DIRS "${ROOT}/openisnoclick")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(OIC_ENTITIES "${ROOT}/test/fixtures/entities.yaml")
idf_build_set_property(OIC_BOARD "${ROOT}/test/fixtures/board.json")
idf_build_set_property(OIC_SCREENS "${ROOT}/test/fixtures/screens/room.yaml")
project(oic_app)
