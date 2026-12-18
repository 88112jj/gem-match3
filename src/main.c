#include <windows.h>

/* ui_win32.c 提供：创建窗口、消息循环，返回进程退出码 */
int WINAPI ui_run(void);

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow)
{
    (void)hInst; (void)hPrev; (void)lpCmd; (void)nShow;
    return ui_run();
}
