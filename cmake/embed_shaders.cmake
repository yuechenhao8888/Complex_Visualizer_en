file(READ "${VERT_FILE}" VERT_CONTENT)
file(READ "${FRAG_FILE}" FRAG_CONTENT)

string(CONCAT HEADER_CONTENT
    "#pragma once\n\n"
    "inline constexpr const char* kEmbeddedVertexShader = R\"GLSL_EMBED("
    "${VERT_CONTENT}"
    ")GLSL_EMBED\";\n\n"
    "inline constexpr const char* kEmbeddedFragmentShader = R\"GLSL_EMBED("
    "${FRAG_CONTENT}"
    ")GLSL_EMBED\";\n"
)

file(MAKE_DIRECTORY "${OUT_DIR}")
file(WRITE "${OUT_FILE}.tmp" "${HEADER_CONTENT}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${OUT_FILE}.tmp" "${OUT_FILE}")
file(REMOVE "${OUT_FILE}.tmp")
