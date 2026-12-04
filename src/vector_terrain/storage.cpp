// Stage, verify, back up and replace a vector document without truncating its source. Signed: President.
#include "storage.hpp"
#include "draft.hpp"
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <algorithm>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace ps::vector_terrain {
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct TempFile {std::filesystem::path path;HANDLE handle=INVALID_HANDLE_VALUE;bool owned=false;~TempFile(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);if(owned)DeleteFileW(path.c_str());}};
}
std::string read_document(const std::filesystem::path& path){std::ifstream input(path,std::ios::binary);require(bool(input),"Cannot read vector terrain document");std::string result((std::istreambuf_iterator<char>(input)),{});require(!input.bad(),"Cannot read vector terrain document");return result;}
void save_document(const std::filesystem::path& path,const std::string& expected,const std::string& document){
 Draft validated(decode(document));require(validated.saveable()==document,"Vector document is not a validated canonical snapshot");require(read_document(path)==expected,"Vector terrain changed externally; save refused");
 TempFile temporary;temporary.path=path;temporary.path+=L".vector-tmp";temporary.handle=CreateFileW(temporary.path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);require(temporary.handle!=INVALID_HANDLE_VALUE,"Vector temporary file could not be created; existing temporary files are preserved");temporary.owned=true;
 size_t offset=0;while(offset<document.size()){DWORD written=0;DWORD size=DWORD(std::min<size_t>(document.size()-offset,1024*1024));require(WriteFile(temporary.handle,document.data()+offset,size,&written,nullptr)&&written==size,"Vector temporary write failed");offset+=written;}require(FlushFileBuffers(temporary.handle),"Vector temporary flush failed");require(CloseHandle(temporary.handle),"Vector temporary close failed");temporary.handle=INVALID_HANDLE_VALUE;
 require(read_document(temporary.path)==document,"Vector temporary verification failed");require(read_document(path)==expected,"Vector terrain changed externally; save refused");auto backup=path;backup+=L".bak";std::filesystem::copy_file(path,backup,std::filesystem::copy_options::overwrite_existing);require(read_document(path)==expected,"Vector terrain changed externally; save refused");require(MoveFileExW(temporary.path.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH),"Vector terrain replacement failed");temporary.owned=false;
}
}
