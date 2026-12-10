function(call)
    execute_process(COMMAND "${STUDIO}" ${ARGN} RESULT_VARIABLE code OUTPUT_VARIABLE reply)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "Studio returned ${code}: ${reply}")
    endif()
    set(out "${reply}" PARENT_SCOPE)
endfunction()

call(simulate "${SAMPLE}/scene.json" "${SAMPLE}/mission.json")
string(JSON closed GET "${out}" steps 0 blocked)
string(JSON door GET "${out}" steps 1 event)
string(JSON crossed GET "${out}" steps 2 blocked)
string(JSON supply GET "${out}" steps 3 event)
string(JSON radio GET "${out}" steps 6 event)
string(JSON complete GET "${out}" complete)
if(NOT closed OR crossed OR NOT door STREQUAL "door_opened" OR
    NOT supply STREQUAL "supply_collected" OR NOT radio STREQUAL "mission_completed" OR NOT complete)
    message(FATAL_ERROR "Outpost mission failed: ${out}")
endif()

file(MAKE_DIRECTORY "${WORK}")
file(WRITE "${WORK}/outside.json" [=[
[
 {"op":"move","dx":2.7,"dz":0},
 {"op":"move","dx":0,"dz":-1.05},
 {"op":"use"}
]
]=])
call(simulate "${SAMPLE}/scene.json" "${WORK}/outside.json")
string(JSON missing GET "${out}" steps 2 event)
string(JSON premature GET "${out}" complete)
if(NOT missing STREQUAL "radio_needs_supply" OR premature)
    message(FATAL_ERROR "The radio accepted a premature interaction: ${out}")
endif()

file(WRITE "${WORK}/walls.json" [=[
[
 {"op":"move","dx":0,"dz":-5},
 {"op":"use"},
 {"op":"move","dx":0,"dz":-2.23},
 {"op":"move","dx":-5,"dz":0}
]
]=])
call(simulate "${SAMPLE}/scene.json" "${WORK}/walls.json")
string(JSON wall GET "${out}" steps 3 blocked)
string(JSON x GET "${out}" steps 3 position 0)
if(NOT wall OR x LESS -6.75 OR x GREATER -6.55)
    message(FATAL_ERROR "Interior wall did not block traversal: ${out}")
endif()

if(VIDEO)
    call(capture-play "${SAMPLE}/scene.json" "${SAMPLE}/interior.json" "${WORK}/interior.bmp" first)
    file(SIZE "${WORK}/interior.bmp" bytes)
    if(bytes LESS 1500000)
        message(FATAL_ERROR "First-person capture is missing or incomplete")
    endif()
endif()
