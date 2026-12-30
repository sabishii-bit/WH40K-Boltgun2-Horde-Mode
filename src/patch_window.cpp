// Native controls keep the patcher usable with the keyboard and without a web runtime.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shobjidl.h>
#include "patcher.hpp"
#include <algorithm>
#include <memory>
#include <thread>

namespace {
using namespace bg;
namespace fs=std::filesystem;
constexpr int source=101,target=102,browse=111,findGames=120,
              checkFiles=121,restore=122,apply=123;
constexpr int finished=WM_APP+1;
constexpr int fieldCount=target-source+1,rowHeight=83;
constexpr int statusTop=112+fieldCount*rowHeight,footerTop=statusTop+83;
constexpr int width=780,height=footerTop+92;
constexpr COLORREF bgColor=RGB(26,28,30), header=RGB(32,34,36),field=RGB(17,19,21),
    line=RGB(65,68,69),ink=RGB(241,238,228),muted=RGB(179,183,182),
    accent=RGB(228,181,107),green=RGB(135,213,161),red=RGB(255,148,129);
constexpr const wchar_t* labels[fieldCount]={L"Boltgun folder",L"Boltgun 2 folder"};

std::wstring content(HWND item) {
    std::wstring str(GetWindowTextLengthW(item)+1,L'\0');
    str.resize(GetWindowTextW(item,str.data(),static_cast<int>(str.size())));
    return str;
}
void fill(HDC dc,RECT r,COLORREF color) {
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
void frame(HDC dc,RECT r,COLORREF color) {
    SetDCBrushColor(dc,color);
    FrameRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
void text(HDC dc,HFONT font,RECT area,const std::wstring& s,COLORREF color,UINT flags=DT_LEFT) {
    auto old=SelectObject(dc,font);
    SetTextColor(dc,color);
    SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,s.c_str(),-1,&area,flags|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
    SelectObject(dc,old);
}
// Keep the drive and filename visible at rest. The edit retains the complete
// path, including when the user tabs into it, selects it or copies it.
LRESULT CALLBACK pathEdit(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {
    if (msg==WM_PAINT && GetFocus()!=w) {
        PAINTSTRUCT ps{};
        auto dc=BeginPaint(w,&ps);
        RECT box{};
        GetClientRect(w,&box);
        fill(dc,box,field);
        auto margins=SendMessageW(w,EM_GETMARGINS,0,0);
        box.left+=LOWORD(margins);
        box.right-=HIWORD(margins);
        auto f=reinterpret_cast<HFONT>(SendMessageW(w,WM_GETFONT,0,0));
        text(dc,f,box,content(w),ink,DT_PATH_ELLIPSIS);
        EndPaint(w,&ps);
        return 0;
    }
    if (msg==WM_SETFOCUS || msg==WM_KILLFOCUS || msg==WM_SETTEXT) InvalidateRect(w,nullptr,FALSE);
    return DefSubclassProc(w,msg,wp,lp);
}
void stroke(HDC dc,POINT a,POINT b,int weight,COLORREF color) {
    auto pen=CreatePen(PS_SOLID,weight,color);
    auto old=SelectObject(dc,pen);
    MoveToEx(dc,a.x,a.y,nullptr);
    LineTo(dc,b.x,b.y);
    SelectObject(dc,old);
    DeleteObject(pen);
}
struct Window {
    HWND win{},edits[fieldCount]{},picks[fieldCount]{},names[fieldCount]{};
    HWND find{},verify{},remove{},install{},heading{},detail{};
    HFONT label{},body{},pathFont{},captionFont{},title{};
    HBRUSH background=CreateSolidBrush(bgColor),input=CreateSolidBrush(field);
    int dpi=96;
    bool busy=false,updating=false;
    InstallPaths initial;
    Report status;
    std::thread worker;
    struct Result {InstallPaths paths; Report view;};
    Result result;
    ~Window() {
        if (worker.joinable()) worker.join();
        freeFonts();
        DeleteObject(background);
        DeleteObject(input);
    }
    void freeFonts() {
        for (auto f:{label,body,pathFont,captionFont,title}) if (f) DeleteObject(f);
    }
    int u(int units) const {return MulDiv(units,dpi,96);}
    RECT area(int x,int y,int w,int h) const {return {u(x),u(y),u(x+w),u(y+h)};}
    HFONT font(int size,int weight,const wchar_t* family=L"Segoe UI") const {
        return CreateFontW(-u(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,family);
    }
    void fonts() {
        freeFonts();
        body=font(15,FW_NORMAL);
        pathFont=font(14,FW_NORMAL);
        label=font(15,FW_SEMIBOLD);
        captionFont=font(13,FW_SEMIBOLD);
        title=font(38,FW_BOLD,L"Bahnschrift SemiCondensed");
        for (auto item:edits) SendMessageW(item,WM_SETFONT,reinterpret_cast<WPARAM>(pathFont),TRUE);
        for (auto item:names) SendMessageW(item,WM_SETFONT,reinterpret_cast<WPARAM>(label),TRUE);
        SendMessageW(heading,WM_SETFONT,reinterpret_cast<WPARAM>(label),TRUE);
        SendMessageW(detail,WM_SETFONT,reinterpret_cast<WPARAM>(body),TRUE);
    }
    HWND child(const wchar_t* kind,const wchar_t* value,int id,DWORD style,RECT r) const {
        return CreateWindowExW(0,kind,value,WS_CHILD|WS_VISIBLE|style,r.left,r.top,
           r.right-r.left,r.bottom-r.top,win,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
           GetModuleHandleW(nullptr),nullptr);
    }
    HWND button(const wchar_t* caption,int id,RECT r) const {
        return child(L"BUTTON",caption,id,WS_TABSTOP|BS_OWNERDRAW,r);
    }
    void widgets() {
        find=button(L"Find in Steam",findGames,area(608,29,140,38));
        for (int i=0;i<fieldCount;++i) {
            int y=116+rowHeight*i;
            names[i]=child(L"STATIC",labels[i],130+i,SS_NOPREFIX,area(32,y,190,23));
            edits[i]=child(L"EDIT",L"",source+i,WS_TABSTOP|ES_AUTOHSCROLL,area(44,y+36,574,20));
            SetWindowSubclass(edits[i],pathEdit,1,0);
            SendMessageW(edits[i],EM_SETLIMITTEXT,32000,0);
            picks[i]=button(L"Browse…",browse+i,area(642,y+26,106,40));
        }
        heading=child(L"STATIC",L"",134,SS_NOPREFIX,area(64,statusTop+9,684,22));
        detail=child(L"STATIC",L"",135,SS_NOPREFIX,area(64,statusTop+34,684,48));
        verify=button(L"Check files",checkFiles,area(32,footerTop+22,128,42));
        remove=button(L"Restore original",restore,area(402,footerTop+22,162,42));
        install=button(L"Install mod",apply,area(576,footerTop+22,172,42));
        fonts();
    }
    void paint(HDC dc) const {
        fill(dc,area(0,0,width,height),bgColor);
        fill(dc,area(0,0,width,96),header);
        fill(dc,area(0,95,width,1),line);
        fill(dc,area(32,95,88,2),accent);
        SetTextCharacterExtra(dc,u(2));
        text(dc,captionFont,area(32,15,420,22),L"BOLTGUN 2",accent);
        SetTextCharacterExtra(dc,0);
        text(dc,title,area(30,31,540,50),L"Horde Mode Patcher",ink);
        for (int i=0;i<fieldCount;++i) {
            auto r=area(32,142+rowHeight*i,598,40);
            fill(dc,r,field);
            frame(dc,r,GetFocus()==edits[i]?accent:line);
        }
        auto color=busy?accent:status.error?red:status.patched && !status.needsUpdate?green:accent;
        fill(dc,area(32,statusTop,716,1),line);
        auto old=SelectObject(dc,GetStockObject(NULL_BRUSH));
        auto pen=CreatePen(PS_SOLID,u(2),color);
        auto last=SelectObject(dc,pen);
        Ellipse(dc,u(33),u(statusTop+10),u(53),u(statusTop+30));
        if (status.error || !status.canApply || status.needsUpdate) {
            fill(dc,area(42,statusTop+15,2,6),color);
            fill(dc,area(42,statusTop+23,2,2),color);
        } else {
            stroke(dc,{u(38),u(statusTop+19)},{u(42),u(statusTop+23)},u(2),color);
            stroke(dc,{u(42),u(statusTop+23)},{u(48),u(statusTop+16)},u(2),color);
        }
        SelectObject(dc,old);
        SelectObject(dc,last);
        DeleteObject(pen);
        fill(dc,area(0,footerTop,width,1),line);
    }
    void drawButton(DRAWITEMSTRUCT& item) const {
        auto dc=item.hDC;
        bool primary=item.CtlID==apply;
        bool enabled=!(item.itemState&ODS_DISABLED);
        bool pressed=(item.itemState&ODS_SELECTED)!=0;
        bool hot=(item.itemState&ODS_HOTLIGHT)!=0;
        RECT r=item.rcItem;
        auto color=primary?RGB(33,27,18):ink;
        if (!enabled) color=RGB(138,140,140);
        fill(dc,r,!enabled?RGB(39,41,43):primary?
            (pressed?RGB(197,147,82):hot?RGB(249,203,128):accent):
            (pressed?field:hot?RGB(62,65,68):RGB(45,48,52)));
        frame(dc,r,primary && enabled?accent:enabled?RGB(87,90,92):line);
        if (item.itemState&ODS_FOCUS) {
            auto inset=u(4);
            InflateRect(&r,-inset,-inset);
            frame(dc,r,primary?field:accent);
        }
        text(dc,label,item.rcItem,content(item.hwndItem),color,DT_CENTER);
    }
    void show(Report next) {
        status=std::move(next);
        SetWindowTextW(heading,status.heading.c_str());
        SetWindowTextW(detail,status.detail.c_str());
        SetWindowTextW(install,status.canRestore?L"Update mod":L"Install mod");
        EnableWindow(install,!busy && status.canApply);
        EnableWindow(remove,!busy && status.canRestore);
        EnableWindow(verify,!busy);
        EnableWindow(find,!busy);
        for (auto b:picks) EnableWindow(b,!busy);
        for (auto e:edits) SendMessageW(e,EM_SETREADONLY,busy,0);
        InvalidateRect(win,nullptr,FALSE);
    }
    void setPaths(const InstallPaths& p) {
        updating=true;
        SetWindowTextW(edits[0],p.source.c_str());
        SetWindowTextW(edits[1],p.target.c_str());
        updating=false;
    }
    InstallPaths inputs() const {
        auto path=[&](int i) {
            auto value=content(edits[i]);
            auto start=value.find_first_not_of(L" \t\"");
            if (start==value.npos) return fs::path{};
            return fs::path(value.substr(start,value.find_last_not_of(L" \t\"")-start+1));
        };
        return {path(0),path(1),{}};
    }
    void start(int action,InstallPaths paths) {
        if (busy) return;
        busy=true;
        auto now=status;
        now.error=false;
        now.heading=action==findGames?L"Looking for games…":action==restore?L"Restoring launcher…":
                    action==apply?L"Building Horde Mode…":L"Checking files…";
        now.detail=action==apply?L"Reading the arena from Boltgun and checking the launcher.":
                   action==restore?L"Disabling the mod and restoring Boltgun2.exe.":L"";
        show(now);
        worker=std::thread([this,action,paths=std::move(paths)]() mutable {
            Report view;
            try {
                if (action==findGames) discover(paths);
                if (action==apply || action==restore) change(paths,action==apply);
                view=inspect(paths);
                if (action==restore && !view.canRestore) {
                    view.heading=L"Original launcher restored";
                    view.detail=L"Horde Mode is disabled. You can start Boltgun 2 in Steam.";
                    view.error=false;
                } else if (action==checkFiles && !view.error && !view.needsUpdate) {
                    view.detail=L"Found both games. The Boltgun 2 launcher passed verification.";
                }
            } catch (const std::exception& e) {
                view=inspect(paths);
                view.error=true;
                view.heading=L"Couldn’t finish";
                wchar_t buffer[1024]{};
                if (MultiByteToWideChar(CP_UTF8,0,e.what(),-1,buffer,1024))
                    view.detail=buffer;
                else view.detail=L"Check the selected folders and your write permissions.";
            }
            result={std::move(paths),std::move(view)};
            PostMessageW(win,finished,action,0);
        });
    }
    void browseFor(int i) {
        IFileOpenDialog* raw=nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&raw)))) {
            auto next=status;
            next.detail=L"Paste a full path in the field. The folder picker is unavailable.";
            next.error=true;
            show(next);
            return;
        }
        auto release=[](IFileOpenDialog* p){p->Release();};
        std::unique_ptr<IFileOpenDialog,decltype(release)> dlg(raw,release);
        DWORD flags=0;
        dlg->GetOptions(&flags);
        dlg->SetOptions(flags|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT|FOS_PICKFOLDERS);
        dlg->SetTitle(labels[i]);
        fs::path path=content(edits[i]);
        IShellItem* item=nullptr;
        if (!path.empty() && SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item)))) {
            dlg->SetFolder(item);
            item->Release();
        }
        if (SUCCEEDED(dlg->Show(win)) && SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR value=nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&value))) {
                SetWindowTextW(edits[i],value);
                CoTaskMemFree(value);
                start(checkFiles,inputs());
            }
            item->Release();
        }
    }
    void command(int id,int code) {
        if (busy || updating) return;
        if (id>=source && id<=target) {
            if (code==EN_CHANGE) show({L"Paths changed",L"Select Check files to verify these paths."});
            else if (code==EN_SETFOCUS || code==EN_KILLFOCUS) InvalidateRect(win,nullptr,FALSE);
            return;
        }
        if (code!=BN_CLICKED) return;
        if (id>=browse && id<browse+fieldCount) browseFor(id-browse);
        else if (id==findGames) start(findGames,{});
        else if (id==checkFiles || (id==apply && status.canApply) || (id==restore && status.canRestore))
            start(id,inputs());
        else if (id==IDCANCEL) SendMessageW(win,WM_CLOSE,0,0);
    }
    LRESULT process(UINT msg,WPARAM wp,LPARAM lp) {
        switch (msg) {
        case WM_CREATE:
            widgets();
            setPaths(initial);
            start(findGames,initial);
            return 0;
        case WM_COMMAND: command(LOWORD(wp),HIWORD(wp)); return 0;
        case finished:
            worker.join();
            busy=false;
            if (wp==findGames) setPaths(result.paths);
            show(std::move(result.view));
            return 0;
        case WM_CTLCOLORSTATIC: case WM_CTLCOLOREDIT: {
            auto dc=reinterpret_cast<HDC>(wp);
            auto item=reinterpret_cast<HWND>(lp);
            bool edit=item==edits[0] || item==edits[1];
            auto color=ink;
            if (item==detail) color=muted;
            if (item==heading) color=busy?accent:status.error?red:status.patched && !status.needsUpdate?green:accent;
            SetTextColor(dc,color);
            SetBkColor(dc,edit?field:bgColor);
            return reinterpret_cast<LRESULT>(edit?input:background);
        }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            auto dc=BeginPaint(win,&ps);
            paint(dc);
            EndPaint(win,&ps);
            return 0;
        }
        case WM_DRAWITEM: drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lp)); return TRUE;
        case WM_CLOSE:
            if (!busy) DestroyWindow(win);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(win,msg,wp,lp);
    }
    static LRESULT CALLBACK dispatch(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
        auto p=reinterpret_cast<Window*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if (msg==WM_NCCREATE) {
            p=static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            p->win=w;
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(p));
        }
        if (p) return p->process(msg,wp,lp);
        return DefWindowProcW(w,msg,wp,lp);
    }
};
} // namespace

int bg::patchWindow(InstallPaths paths) {
    SetProcessDPIAware();
    const auto com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
    WNDCLASSW wc{};
    wc.lpfnWndProc=Window::dispatch;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    wc.lpszClassName=L"BoltgunHordePatcher";
    if (!RegisterClassW(&wc)) return 1;
    Window window;
    window.initial=std::move(paths);
    auto dc=GetDC(nullptr);
    window.dpi=GetDeviceCaps(dc,LOGPIXELSY);
    ReleaseDC(nullptr,dc);
    constexpr DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    auto box=window.area(0,0,width,height);
    constexpr DWORD exStyle=WS_EX_DLGMODALFRAME; // Keep the title bar free of the default app icon.
    AdjustWindowRectEx(&box,style,FALSE,exStyle);
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    int w=box.right-box.left,h=box.bottom-box.top;
    HWND win=CreateWindowExW(exStyle,wc.lpszClassName,L"Boltgun 2 Horde Mode Patcher",style,
        (work.left+work.right-w)/2,(work.top+work.bottom-h)/2,w,h,nullptr,nullptr,wc.hInstance,&window);
    if (!win) return 1;
    if (auto dwm=LoadLibraryExW(L"dwmapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        using SetAttribute=HRESULT (WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
        auto attr=reinterpret_cast<SetAttribute>(GetProcAddress(dwm,"DwmSetWindowAttribute"));
        BOOL enabled=TRUE;
        if (attr) attr(win,20,&enabled,sizeof(enabled));
        FreeLibrary(dwm);
    }
    ShowWindow(win,SW_SHOWNORMAL);
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        if (msg.message==WM_KEYDOWN && msg.wParam==VK_RETURN) {
            HWND focus=GetFocus();
            auto id=GetDlgCtrlID(focus);
            if (id>=source && id<=target) focus=window.verify;
            if (focus && IsWindowEnabled(focus)) SendMessageW(focus,BM_CLICK,0,0);
            continue;
        }
        if (!IsDialogMessageW(win,&msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}
