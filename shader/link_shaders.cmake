# Overlapping builds must not append to the same shader files.
file(LOCK "${CMAKE_CURRENT_BINARY_DIR}/sprv/link_shaders.lock")

file(GLOB SOURCES
    "sprv/*.sprv"
  )

set(HEADER "${CMAKE_CURRENT_BINARY_DIR}/sprv/shader.h.tmp")
set(CPP    "${CMAKE_CURRENT_BINARY_DIR}/sprv/shader.cpp.tmp")

file(WRITE ${HEADER}
  "#include <cstdint>\n"
  "#include <string_view>\n"
  "#include <string>\n"
  "#include <stdexcept>\n"
  "\n"
  "struct GothicShader {\n"
  "  const char* data;\n"
  "  size_t      len;\n"
)

foreach(i ${SOURCES})
  get_filename_component(NAME ${i} NAME)
  string(REPLACE "." "_" CLEAN_NAME ${NAME})
  file(APPEND ${HEADER} "  static const GothicShader ${CLEAN_NAME};\n")
endforeach()
file(APPEND ${HEADER} "  static GothicShader get(std::string_view name);\n")
file(APPEND ${HEADER} "  };\n")

file(APPEND ${HEADER} "inline GothicShader GothicShader::get(std::string_view name) {\n")
foreach(i ${SOURCES})
  get_filename_component(NAME ${i} NAME)
  string(REPLACE "." "_" CLEAN_NAME ${NAME})
  file(APPEND ${HEADER} "  if(\"${NAME}\"==name)\n")
  file(APPEND ${HEADER} "    return ${CLEAN_NAME};\n")
endforeach()
file(APPEND ${HEADER} "  throw std::runtime_error(\"shader not found: \"+std::string(name));\n")
file(APPEND ${HEADER} "  }\n")

file(WRITE ${CPP}
  "#include \"shader.h\"\n")

foreach(i ${SOURCES})
  get_filename_component(NAME ${i} NAME)
  string(REPLACE "." "_" CLEAN_NAME ${NAME})
  file(READ "${i}" SHADER_SPRV HEX)
  string(LENGTH ${SHADER_SPRV} SHADER_SPRV_LEN)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," SHADER_SPRV ${SHADER_SPRV})

  file(APPEND ${CPP} "alignas(uint32_t) static const uint8_t SRC_${CLEAN_NAME}[] = {${SHADER_SPRV}};\n")
endforeach()
file(APPEND ${CPP} "\n")

foreach(i ${SOURCES})
  get_filename_component(NAME ${i} NAME)
  string(REPLACE "." "_" CLEAN_NAME ${NAME})
  file(APPEND ${CPP} "const GothicShader GothicShader::${CLEAN_NAME} = {")
  file(APPEND ${CPP} "reinterpret_cast<const char*>(SRC_${CLEAN_NAME}),sizeof(SRC_${CLEAN_NAME})")
  file(APPEND ${CPP} "};\n")
endforeach()
file(APPEND ${CPP} "\n")

file(RENAME "${HEADER}" "${CMAKE_CURRENT_BINARY_DIR}/sprv/shader.h")
file(RENAME "${CPP}"    "${CMAKE_CURRENT_BINARY_DIR}/sprv/shader.cpp")
