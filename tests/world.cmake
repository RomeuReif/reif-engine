function(call expected)
    execute_process(COMMAND "${WORLD}" ${ARGN} RESULT_VARIABLE code OUTPUT_VARIABLE response)
    if(NOT code EQUAL expected)
        message(FATAL_ERROR "world returned ${code}, expected ${expected}: ${response}")
    endif()
    set(out "${response}" PARENT_SCOPE)
endfunction()

set(world "${SAMPLE}/outpost.world.json")
set(replay "${SAMPLE}/acceptance.replay.json")
call(0 replay "${world}" "${replay}")
set(first "${out}")
call(0 replay "${world}" "${replay}")
if(NOT first STREQUAL out)
    message(FATAL_ERROR "replay of the same binary produced another result")
endif()
string(JSON hit GET "${out}" checks 1 found 1)
if(NOT hit STREQUAL "cabin")
    message(FATAL_ERROR "replay missed the expected cabana contact")
endif()

call(0 force "${world}" crate.physics 150 0 0 30)
string(JSON forceX GET "${out}" result entities "crate.physics" transform position 0)
if(forceX LESS -1.05)
    message(FATAL_ERROR "force did not move the dynamic body")
endif()
call(2 force "${world}" cabin 10 0 0 1)

file(MAKE_DIRECTORY "${WORK}")
file(RELATIVE_PATH stagingScene "${WORK}" "${SAMPLE}/../outpost/scene.json")
file(READ "${world}" original)
string(JSON staged SET "${original}" scene "\"${stagingScene}\"")
set(copy "${WORK}/world.json")
file(WRITE "${copy}" "${staged}")
set(body "${WORK}/temporary.json")
file(WRITE "${body}" [=[
{"id":"probe.box","motion":"fixed","position":[14,2,8],"halfExtents":[0.4,0.4,0.4]}
]=])
call(0 create "${copy}" "${body}")
call(0 inspect "${copy}" probe.box)
string(JSON kind GET "${out}" entity components body kind)
if(NOT kind STREQUAL "fixed")
    message(FATAL_ERROR "missing rigid-body component")
endif()
file(SHA256 "${copy}" before)
call(2 create "${copy}" "${body}")
file(SHA256 "${copy}" after)
if(NOT after STREQUAL before)
    message(FATAL_ERROR "invalid edit changed the world manifest")
endif()
call(0 raycast "${copy}" 14 2 10 14 2 6)
string(JSON ray GET "${out}" entity)
if(NOT ray STREQUAL "probe.box")
    message(FATAL_ERROR "raycast missed the new box")
endif()
call(0 remove "${copy}" probe.box)
call(2 inspect "${copy}" probe.box)

set(live "${WORK}/live.json")
file(WRITE "${live}" [=[
{"schemaVersion":1,"steps":[
 {"create":{"id":"live.box","motion":"fixed","position":[14,2,8],"halfExtents":[0.4,0.4,0.4]}},
 {"raycast":{"name":"body exists","from":[14,2,10],"to":[14,2,6],"expect":"live.box"}},
 {"remove":"live.box"},
 {"raycast":{"name":"body removed","from":[14,2,10],"to":[14,2,6],"expect":""}}
]}
]=])
call(0 replay "${world}" "${live}")
