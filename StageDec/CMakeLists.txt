set(STAGEDEC_INCLUDE
"include/pch.h"
"include/StageDAT.h"
"include/StageDec.h"
"include/Utility.h"
)
set(STAGEDEC_SRC
"src/pch.cpp"
"src/StageDAT.cpp"
"src/StageDec.cpp"
"src/Utility.cpp"
)
set(STAGEDEC_RES "res/strlist.txt")
set(SAMPLES_FILES
"${CMAKE_SOURCE_DIR}/Assets/Samples/Extract.bat"
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}  FILES ${STAGEDEC_INCLUDE})
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}  FILES ${STAGEDEC_SRC})
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}  FILES ${STAGEDEC_RES})
source_group(TREE ${CMAKE_SOURCE_DIR}          FILES ${SAMPLES_FILES})


find_package(CLI11 CONFIG REQUIRED)
find_package(ZLIB REQUIRED)

add_executable(StageDec
${STAGEDEC_INCLUDE} 
${STAGEDEC_SRC}
${STAGEDEC_RES}
${SAMPLES_FILES}
)

if(MSVC)
target_include_directories(StageDec PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_precompile_headers(StageDec PRIVATE "include/pch.h")
endif()

target_link_libraries(StageDec PRIVATE CLI11::CLI11)
target_link_libraries(StageDec PRIVATE ZLIB::ZLIB)

install(TARGETS StageDec DESTINATION "Tool/StageDec")
install(FILES ${STAGEDEC_RES} ${SAMPLES_FILES} DESTINATION "Tool/StageDec")