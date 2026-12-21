#ifndef LIB_LIBRARY_H_
#define LIB_LIBRARY_H_

#include <lib/winapp.h>
#include <string>
#include <map>

namespace win32
{

class Library
{
public:
    typedef std::pair<x86::reg32, MethodPtr> Symbol;
    Library(const char* name);
    ~Library();

    inline Library& registerSymbol(const char* name, MethodPtr symbol)
    {
        m_methods.insert(std::make_pair(std::string(name), std::make_pair(getSymbolIndex(), symbol)));
        return *this;
    }

    // An export that is translated guest code: registered at its own address by its module.
    inline Library& registerAddress(const char* name, x86::reg32 address)
    {
        m_methods.insert(std::make_pair(std::string(name), std::make_pair(address, MethodPtr(nullptr))));
        return *this;
    }
    // DllMain of a guest module, run by the first LoadLibrary.
    void setEntry(x86::reg32 entry, x86::reg32 base) { m_entry = entry; m_base = base; }
    // The first LoadLibrary after the start or after the last FreeLibrary: gives the entry to run. A module that was freed
    // starts again with its memory as it was before its first start (a copy, because the import table is filled in by then).
    x86::reg32 acquire()
    {
        if (m_uses++ || !m_entry)
            return 0;
        if (m_fresh.empty())
            m_fresh.assign(g_guestBase + m_base, g_guestBase + m_base + m_size);
        else
            memcpy(g_guestBase + m_base, m_fresh.data(), m_size);
        return m_entry;
    }
    void release() { if (m_uses) --m_uses; }
    void setSize(x86::reg32 size) { m_size = size; }
    x86::reg32 base() const { return m_base; }

    Symbol operator[](const std::string& symbolName)
    {
        return m_methods[symbolName];
    }

    // Pseudo-address of an exported symbol, 0 if the library has none.
    x86::reg32 find(const std::string& symbolName) const
    {
        const auto it = m_methods.find(symbolName);
        return it == m_methods.end() ? 0 : it->second.first;
    }

    // By file name, ignoring case and any directory in front of it; ".dll" is implied without an extension.
    static Library* findLibrary(std::string name);
    void registerSymbols(WinApplication* app);

private:
    static x86::reg32 getSymbolIndex();

private:
    Library* m_next;
    const std::string m_name;
    std::map<std::string, Symbol > m_methods;
    x86::reg32 m_entry = 0;
    x86::reg32 m_uses = 0;
    x86::reg32 m_size = 0;
    std::vector<x86::reg8> m_fresh;
    x86::reg32 m_base = 0;
};

class LibraryHandle : public GenericResource
{
public:
    LibraryHandle(const char* name);
    ~LibraryHandle();

    inline operator void*() const { return m_library; }
    inline Library* getLibrary() { return m_library; }
    void registerSymbols(win32::WinApplication* application);

private:
    Library* m_library;
};

}

#endif

