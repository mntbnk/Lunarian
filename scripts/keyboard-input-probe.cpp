#include "windows-keyboard-input.hpp"
#include <fstream>
#include <iostream>
#include <filesystem>
int main(int argc,char **argv){try{
    if(argc>2)return 2;
    wchar_t module[32768]{};const auto length=GetModuleFileNameW(nullptr,module,32768);
    if(!length || length==32768)throw std::runtime_error("Cannot find diagnostic executable path");
    const auto path=argc==2?std::filesystem::path(argv[1]):std::filesystem::path(module).parent_path()/L"keyboard-live.log";
    std::ofstream log(path);if(!log)throw std::runtime_error("Cannot open diagnostic log");
    ff4::WindowsKeyboardInput source;bool previous_available=false;std::uint32_t previous=0xffffffff;unsigned previous_axes=0;
    unsigned downs=0,ups=0;log<<"input diagnostic; no game attached\n";log.flush();
    const auto end=GetTickCount64()+600000;
    while(!source.closed() && GetTickCount64()<end){const auto state=source.snapshot();
        const auto axes=state?unsigned(state->x)*256+state->y:0;
        if(bool(state)!=previous_available || (state && (state->buttons!=previous || axes!=previous_axes))){
            if(state)log<<"available buttons="<<std::hex<<state->buttons<<std::dec<<" x="<<unsigned(state->x)<<" y="<<unsigned(state->y)<<'\n';
            else log<<"unavailable\n";
            log.flush();previous_available=bool(state);previous=state?state->buttons:0xffffffff;previous_axes=axes;
        }
        if(downs!=source.down_events() || ups!=source.up_events()){
            downs=source.down_events();ups=source.up_events();log<<"events down="<<downs<<" up="<<ups;
            if(const auto observed=source.last_down())log<<" observed-buttons="<<std::hex<<observed->buttons<<std::dec<<" x="<<unsigned(observed->x)<<" y="<<unsigned(observed->y);
            log<<'\n';log.flush();
        }
        Sleep(10);
    }
    log<<"closed-or-timeout\n";return 0;
}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}}
