#pragma once
#include <psp2/display.h>
#include <psp2/types.h>
#include <cstdint>
#include <string>

namespace port
{

void notice(const std::string& title, const std::string& text);
void showFatal(const char* message);

class Progress
{
public:
    Progress(const std::string& title, const std::string& text);
    ~Progress();
    void set(uint64_t done, uint64_t total);

private:
    SceUID             m_block = -1;
    uint32_t*          m_pixels = nullptr;
    SceDisplayFrameBuf m_before;
    bool               m_restore = false;
    int                m_shown = -1;
};

}
