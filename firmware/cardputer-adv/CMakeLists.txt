cmake_minimum_required(VERSION 3.21)
if((DEFINED IDF_TARGET AND NOT IDF_TARGET STREQUAL "esp32s3") OR
   (DEFINED ENV{IDF_TARGET} AND NOT "$ENV{IDF_TARGET}" STREQUAL "esp32s3"))
    message(FATAL_ERROR "Cardputer ADV requires esp32s3")
endif()
set(IDF_TARGET "esp32s3")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(basalt_cardputer_adv)
