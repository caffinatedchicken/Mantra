// SPDX-License-Identifier: GPL-3.0-or-later
// Private WebView2 host shared by the visualizer and lyrics translation units.
namespace {
static bool controller_pending=false, close_requested=false;
static void request_web_close(){
    if(!window)return;
    if(controller_pending){
        close_requested=true;
        ShowWindow(window,SW_HIDE);
    }else DestroyWindow(window);
}
static void startup_failed(){
    controller_pending=false;
    if(close_requested){if(window)DestroyWindow(window);}
    else failure();
}
template<class Interface> struct Handler:Interface{
    ULONG refs=1;unsigned epoch=generation;GUID iid{};
    Handler(const wchar_t *guid){CLSIDFromString(guid,&iid);}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void **out) override{
        if(!out)return E_POINTER;*out=nullptr;
        if(!IsEqualIID(riid,IID_IUnknown) && !IsEqualIID(riid,iid))return E_NOINTERFACE;
        *out=static_cast<Interface*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs;if(!n)delete this;return n;}
    virtual ~Handler()=default;
    bool current()const{return window && epoch==generation;}
};
struct Message:Handler<ICoreWebView2WebMessageReceivedEventHandler>{
    Message():Handler(L"{57213f19-00e6-49fa-8e07-898ea01ecbd2}"){}
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs *args) override{
        LPWSTR s=nullptr;if(current() && SUCCEEDED(args->TryGetWebMessageAsString(&s))){
            on_message(s);
            CoTaskMemFree(s);
        }return S_OK;
    }
};
struct Ready:Handler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>{
    Ready():Handler(L"{6c4819f3-c9b7-4260-8127-c9f5bde7f68c}"){}
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr,ICoreWebView2Controller *c) override{
        shield_trace_web("controller callback",hr);
        // The user can close the host while the async controller is starting.
        // Explicitly close that late controller so its runtime can drain.
        if(!current()){if(SUCCEEDED(hr) && c)c->Close();return S_OK;}
        controller_pending=false;
        if(close_requested){
            if(SUCCEEDED(hr) && c)c->Close();
            DestroyWindow(window);
            return S_OK;
        }
        if(FAILED(hr)|| !c || FAILED(c->get_CoreWebView2(&browser))){startup_failed();return S_OK;}
        controller=c;c->AddRef();resize();c->put_IsVisible(TRUE);
        HRSRC res=FindResourceW(nullptr,MAKEINTRESOURCEW(page_resource),MAKEINTRESOURCEW(10));
        if(!res){failure();return S_OK;}
        auto src=(const char*)LockResource(LoadResource(nullptr,res));int size=SizeofResource(nullptr,res);
        int n=MultiByteToWideChar(CP_UTF8,0,src,size,nullptr,0);std::wstring html(n,0);
        MultiByteToWideChar(CP_UTF8,0,src,size,html.data(),n);
        EventRegistrationToken token{};auto handler=new Message;browser->add_WebMessageReceived(handler,&token);handler->Release();
        if(FAILED(browser->NavigateToString(html.c_str()))){failure();return S_OK;}
        on_ready();return S_OK;
    }
};
struct RuntimeExit:Handler<ICoreWebView2BrowserProcessExitedEventHandler>{
    WCHAR ticket[40];
    ICoreWebView2Environment5 *observed;
    EventRegistrationToken token{};
    RuntimeExit(const WCHAR *id,ICoreWebView2Environment5 *env):Handler(L"{fa504257-a216-4911-a860-fe8825712861}"),observed(env){
        wcscpy(ticket,id);observed->AddRef();
    }
    ~RuntimeExit(){observed->Release();}
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2Environment*,ICoreWebView2BrowserProcessExitedEventArgs*) override{
        AddRef();
        shield_runtime_exited(ticket);
        observed->remove_BrowserProcessExited(token);
        Release();return S_OK;
    }
};
struct Env:Handler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>{
    WCHAR ticket[40];
    Env(const WCHAR *id):Handler(L"{4e8a3389-c9d8-4bd2-b6b5-124fee6cc14d}"){wcscpy(ticket,id);}
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr,ICoreWebView2Environment *env) override{
        shield_trace_web("environment callback",hr);
        if(FAILED(hr)||!env){if(current())startup_failed();return S_OK;}
        ICoreWebView2Environment5 *observed=nullptr;
        GUID environment5;
        if(FAILED(CLSIDFromString(L"{319e423d-e0d7-4b8d-9254-ae9475de9b17}",&environment5)) ||
           FAILED(env->QueryInterface(environment5,(void**)&observed))){
            if(current())startup_failed();return S_OK;
        }
        auto exitHandler=new RuntimeExit(ticket,observed);
        hr=observed->add_BrowserProcessExited(exitHandler,&exitHandler->token);
        shield_trace_web("exit observer registration",hr);
        exitHandler->Release();observed->Release();
        if(FAILED(hr)){if(current())startup_failed();return S_OK;}
        if(!current())return S_OK;
        auto handler=new Ready;hr=env->CreateCoreWebView2Controller(window,handler);handler->Release();
        if(FAILED(hr))startup_failed();return S_OK;
    }
};
static void start_web_panel(){
    close_requested=false;controller_pending=false;
    wchar_t path[32768],profile[MAX_PATH];
    DWORD len=GetModuleFileNameW(nullptr,path,32768);if(!len || len>=32768 || !wcsrchr(path,L'\\')){failure();return;}
    std::wstring dll(path,wcsrchr(path,L'\\')-path+1);dll+=L"WebView2Loader.dll";
    if(!loader)loader=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    using Create=decltype(&CreateCoreWebView2EnvironmentWithOptions);
    auto create=loader?(Create)GetProcAddress(loader,"CreateCoreWebView2EnvironmentWithOptions"):nullptr;
    if(!create || FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,profile))){failure();return;}
    WCHAR ticket[40];if(!shield_mark_runtime(ticket)){failure();return;}
    controller_pending=true;
    auto handler=new Env(ticket);HRESULT hr=create(nullptr,(std::wstring(profile)+profile_folder).c_str(),nullptr,handler);handler->Release();if(FAILED(hr))startup_failed();
}
}
