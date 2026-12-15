# SPDX-License-Identifier: AGPL-3.0-only
get_filename_component(companion "${editor}" NAME)
set(mesh "resources/ivory/IvoryCart.glb")
if(IS_SYMLINK "${dir}")
    message(FATAL_ERROR "Use a fresh build directory")
endif()
foreach(item IN ITEMS "${companion}" "editor.json" "resources" "resources/ivory"
        "${mesh}" "resources/ivory/NOTICE")
    if(IS_SYMLINK "${dir}/${item}")
        message(FATAL_ERROR "Refuse to follow a link when staging the companion")
    endif()
endforeach()
file(MAKE_DIRECTORY "${dir}/resources/ivory")
configure_file("${editor}" "${dir}/${companion}" COPYONLY)
configure_file("${geometry}" "${dir}/${mesh}" COPYONLY)
configure_file("${source}/resources/ivory/NOTICE" "${dir}/resources/ivory/NOTICE" COPYONLY)
file(SHA256 "${dir}/${mesh}" model)
if(NOT model STREQUAL "${expected}")
    message(FATAL_ERROR "Expected the matching runtime geometry")
endif()
file(SHA256 "${dir}/${companion}" code)
file(READ "${dir}/manifest.json" manifest LIMIT 8192)
string(JSON processor GET "${manifest}" sha256)
string(JSON id GET "${manifest}" id)
file(WRITE "${dir}/editor.json"
    "{\"format\":\"ayeditor\",\"abi\":1,\"id\":\"${id}\",\"backend\":\"qt6-widgets\","
    "\"processorSha256\":\"${processor}\",\"module\":\"${companion}\",\"sha256\":\"${code}\","
    "\"asset\":\"${mesh}\",\"assetSha256\":\"${model}\"}\n")
