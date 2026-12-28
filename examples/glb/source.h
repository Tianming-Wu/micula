#pragma once
#include "model.h"

namespace preview {

// The viewer consumes a single GLB as data. No custom footer or temporary file.
// An explicit path wins over appended bytes, which win over a compiled resource.
struct ModelSource {
    std::filesystem::path path;
    std::vector<char> appended;
    const void *resource=nullptr;
    DWORD resourceSize=0;

    bool Embedded() const { return !appended.empty() || resource; }
    micula::glb::Mesh Read() const {
        if (!appended.empty()) return micula::glb::Load(appended.data(),appended.size());
        if (resource) return micula::glb::Load(resource,resourceSize);
        return micula::glb::Load(path);
    }
    static ModelSource BuiltIn() {
        ModelSource result;
        auto module=GetModuleHandleW(nullptr);
        wchar_t filename[32768];
        DWORD n=GetModuleFileNameW(module,filename,DWORD(std::size(filename)));
        Check(n && n<std::size(filename),"Cannot locate the GLB viewer");
        result.path=filename;
        // The running image has already been loaded by Windows. Use disk offsets,
        // not SizeOfImage, which includes virtual alignment and zero-filled pages.
        auto base=reinterpret_cast<const BYTE*>(module);
        auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        auto nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
        auto section=IMAGE_FIRST_SECTION(nt);
        std::streamoff end=nt->OptionalHeader.SizeOfHeaders;
        for (unsigned i=0;i<nt->FileHeader.NumberOfSections;++i)
            end=std::max(end,std::streamoff(section[i].PointerToRawData)+section[i].SizeOfRawData);
        const auto &cert=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_SECURITY];
        if (cert.Size) end=std::max(end,std::streamoff(cert.VirtualAddress)+cert.Size);

        std::ifstream exe(result.path,std::ios::binary|std::ios::ate);
        Check(bool(exe),"Cannot read the GLB viewer");
        auto length=std::streamoff(exe.tellg())-end;
        if (length>=4) {
            exe.seekg(end);
            uint32_t magic=0;
            Check(bool(exe.read(reinterpret_cast<char*>(&magic),4)),"Cannot read appended data");
            if (magic==0x46546c67) {
                Check(length>20 && length<=micula::glb::MaxFileBytes,"Invalid appended GLB size");
                result.appended.resize(size_t(length));
                exe.seekg(end);
                Check(bool(exe.read(result.appended.data(),length)),"Incomplete appended GLB");
                uint32_t header[3];
                std::memcpy(header,result.appended.data(),sizeof(header));
                Check(header[1]==2 && header[2]==length,"Appended data must be exactly one complete GLB 2.0");
                return result;
            }
        }
        if (auto id=FindResourceW(module,MAKEINTRESOURCEW(301),RT_RCDATA)) {
            result.resourceSize=SizeofResource(module,id);
            auto loaded=LoadResource(module,id);
            result.resource=loaded ? LockResource(loaded) : nullptr;
            Check(result.resource && result.resourceSize,"Cannot read embedded GLB resource");
        }
        return result;
    }
};
} // namespace preview
