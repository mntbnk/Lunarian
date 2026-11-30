#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "keyboard-input-state.hpp"
#include <sstream>
namespace ff4 {
class WindowsKeyboardInput {
public:
    WindowsKeyboardInput(){
        WNDCLASSW cls{};cls.lpfnWndProc=&procedure;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"FF4KeyboardInputCheck";
        cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));cls.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
        if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Cannot register input window");
        hwnd_=CreateWindowExW(0,cls.lpszClassName,L"FF4 keyboard input check",WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,640,260,nullptr,nullptr,cls.hInstance,this);
        if(!hwnd_)throw std::runtime_error("Cannot create input window");
        ShowWindow(hwnd_,SW_SHOWNOACTIVATE);UpdateWindow(hwnd_);
    }
    ~WindowsKeyboardInput(){if(hwnd_)DestroyWindow(hwnd_);}
    WindowsKeyboardInput(const WindowsKeyboardInput &)=delete;
    WindowsKeyboardInput &operator=(const WindowsKeyboardInput &)=delete;
    void pump(){
        if(!hwnd_)return;
        MSG message{};
        while(hwnd_ && PeekMessageW(&message,hwnd_,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
    }
    std::optional<ControllerSamples::Input> snapshot(){
        pump();auto result=state_.snapshot(hwnd_ && GetForegroundWindow()==hwnd_ && GetFocus()==hwnd_);
        const bool changed=bool(last_)!=bool(result) || (last_ && result &&
            (last_->buttons!=result->buttons || last_->x!=result->x || last_->y!=result->y));
        if(hwnd_ && changed){last_=result;InvalidateRect(hwnd_,nullptr,TRUE);UpdateWindow(hwnd_);}return result;
    }
    bool closed() const {return !hwnd_;}
    unsigned down_events() const {return downs_;}
    unsigned up_events() const {return ups_;}
    std::optional<ControllerSamples::Input> last_down() const {return last_down_;}
private:
    static LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM w,LPARAM l){
        auto *self=reinterpret_cast<WindowsKeyboardInput *>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if(message==WM_NCCREATE){self=static_cast<WindowsKeyboardInput *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));self->hwnd_=window;}
        if(!self)return DefWindowProcW(window,message,w,l);
        switch(message){
            case WM_SETFOCUS:self->state_.focus(true);return 0;
            case WM_KILLFOCUS:self->state_.focus(false);self->last_.reset();InvalidateRect(window,nullptr,TRUE);return 0;
            case WM_KEYDOWN:case WM_SYSKEYDOWN:{
                const bool repeat=(l&(1LL<<30))!=0;
                if(self->state_.key(static_cast<unsigned>(w),true)){
                    if(!repeat){
                        ++self->downs_;
                        self->last_=self->state_.snapshot(GetForegroundWindow()==window && GetFocus()==window);
                        self->last_down_=self->last_;
                        InvalidateRect(window,nullptr,TRUE);
                    }
                    return 0;
                }
                return DefWindowProcW(window,message,w,l);
            }
            case WM_KEYUP:case WM_SYSKEYUP:
                if(self->state_.key(static_cast<unsigned>(w),false)){
                    ++self->ups_;
                    self->last_=self->state_.snapshot(GetForegroundWindow()==window && GetFocus()==window);
                    InvalidateRect(window,nullptr,TRUE);
                    return 0;
                }
                return DefWindowProcW(window,message,w,l);
            case WM_CLOSE:DestroyWindow(window);return 0;
            case WM_NCDESTROY:self->state_.close();self->hwnd_=nullptr;SetWindowLongPtrW(window,GWLP_USERDATA,0);return DefWindowProcW(window,message,w,l);
            case WM_PAINT:{PAINTSTRUCT paint{};const auto dc=BeginPaint(window,&paint);RECT rect{};GetClientRect(window,&rect);InflateRect(&rect,-18,-14);
                std::wostringstream text;text<<L"Keyboard input check\nArrows: D-pad | Z/X/A/S: Cross/Circle/Square/Triangle\nQ/E: L/R | Enter: Start | Backspace: Select | I/J/K/L: Analog\n\n";
                if(self->last_)text<<L"Focused. Buttons: 0x"<<std::hex<<self->last_->buttons<<std::dec<<L"   Analog: "<<unsigned(self->last_->x)<<L", "<<unsigned(self->last_->y);
                else text<<L"Click this window to enable input. Unfocused input is unavailable.";
                text<<L"\nObserved key events: "<<self->downs_<<L" down, "<<self->ups_<<L" up";
                const auto content=text.str();DrawTextW(dc,content.c_str(),-1,&rect,DT_LEFT|DT_WORDBREAK);EndPaint(window,&paint);return 0;}
        }
        return DefWindowProcW(window,message,w,l);
    }
    HWND hwnd_=nullptr;KeyboardInputState state_;std::optional<ControllerSamples::Input> last_,last_down_;
    unsigned downs_=0,ups_=0;
};
}
