# Co-op: the missions that follow the original campaign are compiled into the program, so that every
# player has them whatever the folder layout of the package (Windows zip, Mac app, a self-update).
#
# Input:  COOP_MISSION_SOURCES  list of scenario files (.map, .mapx) and saved games (.svx)
# Output: COOP_MISSION_C        C file with one byte array per file and a table of them

set(COOP_MISSION_C "${CMAKE_BINARY_DIR}/coop_mission_files.c")

set(coop_missions_outdated FALSE)
if(NOT EXISTS "${COOP_MISSION_C}")
    set(coop_missions_outdated TRUE)
endif()
foreach(mission_file ${COOP_MISSION_SOURCES} "${CMAKE_CURRENT_LIST_FILE}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${mission_file}")
    if("${mission_file}" IS_NEWER_THAN "${COOP_MISSION_C}")
        set(coop_missions_outdated TRUE)
    endif()
endforeach()

# The list itself is part of what the file was made from
string(SHA1 coop_missions_list_hash "${COOP_MISSION_SOURCES}")
if(NOT "${coop_missions_list_hash}" STREQUAL "${COOP_MISSIONS_LIST_HASH}")
    set(coop_missions_outdated TRUE)
    set(COOP_MISSIONS_LIST_HASH "${coop_missions_list_hash}" CACHE INTERNAL "Files in coop_mission_files.c")
endif()

if(coop_missions_outdated)
    message(STATUS "Writing the co-op missions into ${COOP_MISSION_C}")
    set(coop_missions_text "// Made by cmake/coop_missions.cmake from the files named below. Do not edit.\n")
    string(APPEND coop_missions_text "#include \"game/campaign/extra_missions.h\"\n\n")
    set(coop_missions_table "")
    set(coop_missions_count 0)
    foreach(mission_file ${COOP_MISSION_SOURCES})
        get_filename_component(mission_name "${mission_file}" NAME)
        file(READ "${mission_file}" mission_hex HEX)
        string(LENGTH "${mission_hex}" mission_hex_length)
        math(EXPR mission_size "${mission_hex_length} / 2")
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," mission_bytes "${mission_hex}")
        string(REGEX REPLACE "(0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],0x[0-9a-f][0-9a-f],)"
            "\\1\n" mission_bytes "${mission_bytes}")
        string(APPEND coop_missions_text
            "// ${mission_name}\nstatic const unsigned char file_${coop_missions_count}[] = {\n${mission_bytes}\n};\n\n")
        string(APPEND coop_missions_table
            "    { \"${mission_name}\", file_${coop_missions_count}, ${mission_size} },\n")
        math(EXPR coop_missions_count "${coop_missions_count} + 1")
    endforeach()
    string(APPEND coop_missions_text
        "const extra_mission_file EXTRA_MISSION_FILES[] = {\n${coop_missions_table}};\n\n"
        "const int EXTRA_MISSION_FILE_COUNT = ${coop_missions_count};\n")
    file(WRITE "${COOP_MISSION_C}" "${coop_missions_text}")
endif()
