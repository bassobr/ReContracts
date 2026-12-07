# OpenAL Soft's NONBLOCKING ([[clang::nonblocking]]) on x86 thiscall member functions breaks the MSVC STL's
# std::invoke under clang-cl (_Is_memfunptr has no such specialisation): the attribute is only an analysis hint, off.
file(READ ${FILE} text)
string(REPLACE "#if HAS_ATTRIBUTE(clang::nonblocking)" "#if 0 /* ReContracts: clang-cl x86 */" text "${text}")
file(WRITE ${FILE} "${text}")
