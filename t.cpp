#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int){
    Gdiplus::GdiplusStartupInput si; ULONG_PTR tok;
    Gdiplus::GdiplusStartup(&tok,&si,NULL);
    Gdiplus::Graphics* g = NULL; (void)g;
    DWM_WINDOW_CORNER_PREFERENCE p = DWMWCP_ROUND; (void)p;
    Gdiplus::GdiplusShutdown(tok);
    return 0;
}
