// There is no disc: the runtime's questions about drive D: (added for SuperChix '76) are answered so.
#include <winapi/extra.h>
#include <platform/jobs.h>
namespace win32 { namespace disc
{
bool present() { return false; }
const char* label() { return ""; }
x86::reg32 serial() { return 0; }
x86::reg32 sectors() { return 0; }
std::string hostFile(const std::string&) { return std::string(); }
}}
