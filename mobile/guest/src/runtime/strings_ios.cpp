// The parts of std::string that Apple's C++ library has ready-made, made once more for the game itself: else those take and give
// memory from iOS, while the rest of each string, which is made here, has it from the game's own memory (SlMemory.h). A string
// that is longer than it has room for in itself can't go from the one to the other.
#ifdef __APPLE__
#include <string>

#define MADE_HERE(...) template __VA_ARGS__;

_LIBCPP_BEGIN_NAMESPACE_STD
_LIBCPP_STRING_V1_EXTERN_TEMPLATE_LIST(MADE_HERE, char)
template string operator+ <char, char_traits<char>, allocator<char>>(const char*, const string&);
_LIBCPP_END_NAMESPACE_STD
#endif
