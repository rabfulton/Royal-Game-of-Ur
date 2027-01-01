# The same data must be available in the Qt application and headless core tests.
# Convert little-endian words to native constants, including on big-endian hosts.
file(WRITE "${OUTPUT}" "// Generated from assets/ai by EmbedAI.cmake\n")
foreach(name finkel masters)
    file(READ "${SOURCE}/${name}.end" table HEX)
    string(REGEX REPLACE "(..)(..)" "0x\\2\\1," table "${table}")
    string(REPEAT "0x....," 16 row)
    string(REGEX REPLACE "(${row})" "\\1\n" table "${table}")
    file(APPEND "${OUTPUT}" "constexpr std::uint16_t ${name}_table[] = {${table}};\n")
    file(READ "${SOURCE}/${name}.net" weights HEX)
    string(REGEX REPLACE "(..)(..)(..)(..)" "std::bit_cast<float>(0x\\4\\3\\2\\1u),\n" weights "${weights}")
    file(APPEND "${OUTPUT}" "constexpr float ${name}_weights[] = {${weights}};\n")
endforeach()
