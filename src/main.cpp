#include "pch.h"
//Compressed source
namespace xaml = winrt::Microsoft::UI::Xaml;
namespace controls = winrt::Microsoft::UI::Xaml::Controls;

namespace media = winrt::Microsoft::UI::Xaml::Media;

namespace {
media::SolidColorBrush solid(std::uint32_t argb) {
    media::SolidColorBrush brush;
    brush.Color(winrt::Windows::UI::Color{
        static_cast<std::uint8_t>(argb >> 24), static_cast<std::uint8_t>(argb >> 16),
        static_cast<std::uint8_t>(argb >> 8), static_cast<std::uint8_t>(argb)});
    return brush;
}

std::wstring icon_png_for(std::wstring const& path) {
    if (path.empty()) return {};
    static ULONG_PTR token{};
    static std::once_flag startup;
    std::call_once(startup, [] { Gdiplus::GdiplusStartupInput input; Gdiplus::GdiplusStartup(&token, &input, nullptr); });
    if (!token) return {};
    const auto hash = std::hash<std::wstring>{}(path);
    const auto target = std::filesystem::temp_directory_path() / L"OWinLister-icons" / (std::to_wstring(hash) + L".png");
    std::error_code ec;
    if (std::filesystem::exists(target, ec)) return target.wstring();
    SHFILEINFOW info{};
    if (!SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_ICON | SHGFI_LARGEICON) || !info.hIcon) return {};
    std::filesystem::create_directories(target.parent_path(), ec);
    Gdiplus::Bitmap bitmap(info.hIcon); DestroyIcon(info.hIcon);
    CLSID encoder{}; UINT count{}, bytes{};
    Gdiplus::GetImageEncodersSize(&count, &bytes);
    std::vector<BYTE> buffer(bytes);
    auto* encoders = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buffer.data());
    Gdiplus::GetImageEncoders(count, bytes, encoders);
    bool foundEncoder = false;
    for (UINT i = 0; i < count; ++i) if (wcscmp(encoders[i].MimeType, L"image/png") == 0) { encoder = encoders[i].Clsid; foundEncoder = true; break; }
    if (!foundEncoder) return {};
    if (bitmap.Save(target.c_str(), &encoder) != Gdiplus::Ok) return {};
    return target.wstring();
}
constexpr UINT32 kSdkVersion = 0x00010008; // Windows App SDK 1.8
constexpr UINT32 kBootstrapPackagedNoop = 0x0010;
using BootstrapInitialize = HRESULT (WINAPI*)(UINT32, PCWSTR, PACKAGE_VERSION, UINT32);
using BootstrapShutdown = void (WINAPI*)();
HMODULE bootstrapModule{};
BootstrapShutdown bootstrapShutdown{};
constexpr std::size_t kMaxRows = 10000;

struct HandleCloser { void operator()(HANDLE h) const noexcept { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); } };
using unique_handle = std::unique_ptr<void, HandleCloser>;

std::wstring lower(std::wstring value) {
    if (value.empty()) return value;
    const int required = LCMapStringEx(LOCALE_NAME_USER_DEFAULT, LCMAP_LOWERCASE, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr, 0);
    if (required > 0) {
        std::wstring mapped(static_cast<std::size_t>(required), L'\0');
        if (LCMapStringEx(LOCALE_NAME_USER_DEFAULT, LCMAP_LOWERCASE, value.data(), static_cast<int>(value.size()), mapped.data(), required, nullptr, nullptr, 0) > 0)
            return mapped;
    }
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return value;
}

std::string utf8(std::wstring_view value) {
    if (value.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return "<utf8-conversion-failed>";
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring error_text(DWORD code) {
    wchar_t* raw = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, code, 0, reinterpret_cast<wchar_t*>(&raw), 0, nullptr);
    std::wstring result = n && raw ? std::wstring(raw, n) : L"Windows error " + std::to_wstring(code);
    if (raw) LocalFree(raw);
    while (!result.empty() && (result.back() == L'\r' || result.back() == L'\n' || result.back() == L' ')) result.pop_back();
    return result;
}

std::wstring path_for_pid(DWORD pid) {
    unique_handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    if (!process) return {};
    std::wstring path(32768, L'\0');
    DWORD size = static_cast<DWORD>(path.size());
    if (!QueryFullProcessImageNameW(process.get(), 0, path.data(), &size)) return {};
    path.resize(size);
    return path;
}

std::wstring file_name(std::wstring const& path) {
    if (path.empty()) return L"Unavailable (access denied or process exited)";
    return std::filesystem::path(path).filename().wstring();
}

std::wstring hex_value(std::uintptr_t value) {
    std::wstringstream out; out << L"0x" << std::uppercase << std::hex << value; return out.str();
}

std::wstring csv_quote(std::wstring_view value) {
    std::wstring out = L"\"";
    for (wchar_t c : value) { if (c == L'"') out += L'"'; out += c; }
    out += L'"'; return out;
}

class Diagnostics {
public:
    static Diagnostics& instance() { static Diagnostics d; return d; }
    void write(std::wstring_view level, std::wstring_view message) noexcept {
        try {
            std::lock_guard lock(mutex_);
            const auto now = std::chrono::system_clock::now();
            const std::time_t t = std::chrono::system_clock::to_time_t(now);
            std::tm tm{}; localtime_s(&tm, &t);
            std::filesystem::create_directories(path_.parent_path());
            std::wostringstream line;
            line << std::put_time(&tm, L"%Y-%m-%d %H:%M:%S ") << L"[" << level << L"] " << message << L'\n';
            std::ofstream file(path_, std::ios::binary | std::ios::app);
            if (file) file << utf8(line.str()); 
#ifdef OWINLISTER_DEBUG
            std::wcerr << std::put_time(&tm, L"%H:%M:%S ") << L"[" << level << L"] " << message << std::endl;
#endif
            last_ = std::wstring(level) + L": " + std::wstring(message);
        } catch (...) {}
    }
    std::wstring last() { std::lock_guard lock(mutex_); return last_; }
    std::wstring path() const { return path_.wstring(); }
private:
    Diagnostics() {
        wchar_t* local = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &local)) && local) {
            path_ = std::filesystem::path(local) / L"OWinLister" / L"diagnostics.log";
            CoTaskMemFree(local);
        } else path_ = std::filesystem::temp_directory_path() / L"OWinLister-diagnostics.log";
        write(L"INFO", L"OWinLister started.");
    }
    std::filesystem::path path_;
    std::mutex mutex_;
    std::wstring last_;
};

void debug_log(std::wstring_view message) {
#ifdef OWINLISTER_DEBUG
    Diagnostics::instance().write(L"DEBUG", message);
#else
    (void)message;
#endif
}

struct WindowRecord {
    HWND hwnd{};
    HWND parent{};
    HWND owner{};
    DWORD pid{};
    DWORD tid{};
    std::wstring title, path, className;
    std::wstring titleSearch, pathSearch, processSearch, classSearch, pidSearch, hwndSearch, allSearch;
    RECT rect{};
    std::chrono::steady_clock::time_point firstSeen{};
    LONG_PTR style{}, exStyle{};
    bool visible{}, enabled{}, iconic{}, zoomed{}, cloaked{}, owned{}, tool{}, topmost{}, layered{}, noActivate{}, appWindow{};
    bool closedEvent{};
    bool newEvent{};
};

struct EnumContext {
    std::vector<WindowRecord>* rows{};
    std::unordered_map<DWORD, std::wstring>* pathCache{};
};

BOOL CALLBACK enum_callback(HWND hwnd, LPARAM parameter) noexcept {
    auto& context = *reinterpret_cast<EnumContext*>(parameter);
    auto& rows = *context.rows;
    if (rows.size() >= kMaxRows) return FALSE;
    try {
        WindowRecord r{};
        r.hwnd = hwnd;
        r.firstSeen = std::chrono::steady_clock::now();
        r.parent = GetParent(hwnd);
        r.owner = GetWindow(hwnd, GW_OWNER);
        r.tid = GetWindowThreadProcessId(hwnd, &r.pid);
        const int titleLength = GetWindowTextLengthW(hwnd);
        if (titleLength > 0 && titleLength < 32768) {
            r.title.resize(static_cast<std::size_t>(titleLength) + 1);
            const int copied = GetWindowTextW(hwnd, r.title.data(), static_cast<int>(r.title.size()));
            r.title.resize(copied > 0 ? static_cast<std::size_t>(copied) : 0);
        }
        GetWindowRect(hwnd, &r.rect);
        wchar_t className[512]{};
        const int classLength = GetClassNameW(hwnd, className, static_cast<int>(std::size(className)));
        if (classLength > 0) r.className.assign(className, static_cast<std::size_t>(classLength));
        r.style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        r.exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        r.visible = IsWindowVisible(hwnd) != FALSE;
        r.enabled = IsWindowEnabled(hwnd) != FALSE;
        r.iconic = IsIconic(hwnd) != FALSE;
        r.zoomed = IsZoomed(hwnd) != FALSE;
        r.owned = r.owner != nullptr;
        r.tool = (r.exStyle & WS_EX_TOOLWINDOW) != 0;
        r.topmost = (r.exStyle & WS_EX_TOPMOST) != 0;
        r.layered = (r.exStyle & WS_EX_LAYERED) != 0;
        r.noActivate = (r.exStyle & WS_EX_NOACTIVATE) != 0;
        r.appWindow = (r.exStyle & WS_EX_APPWINDOW) != 0;
        DWORD cloaked = 0;
        r.cloaked = SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0;
        const auto knownPath = context.pathCache->find(r.pid);
        if (knownPath != context.pathCache->end()) r.path = knownPath->second;
        else r.path = context.pathCache->emplace(r.pid, path_for_pid(r.pid)).first->second;
        r.titleSearch = lower(r.title);
        r.pathSearch = lower(r.path);
        r.processSearch = r.path.empty() ? L"" : lower(file_name(r.path));
        r.classSearch = lower(r.className);
        r.pidSearch = std::to_wstring(r.pid);
        r.hwndSearch = lower(hex_value(reinterpret_cast<std::uintptr_t>(r.hwnd)));
        r.allSearch = r.titleSearch + L" " + r.processSearch + L" " + r.pathSearch + L" " + r.classSearch + L" " + r.pidSearch + L" " + r.hwndSearch;
        rows.emplace_back(std::move(r));
        return TRUE;
    } catch (...) {
        Diagnostics::instance().write(L"WARN", L"A window entry could not be read; enumeration continued.");
        return TRUE;
    }
}

std::wstring window_state(WindowRecord const& r) {
    if (r.cloaked) return L"Cloaked";
    if (r.iconic) return L"Minimized";
    if (r.zoomed) return L"Maximized";
    return r.visible ? L"Visible" : L"Hidden";
}

std::wstring style_flags(LONG_PTR value, bool extended) {
    struct Flag { LONG_PTR mask; wchar_t const* name; };
    static constexpr Flag normal[]{{WS_POPUP,L"WS_POPUP"},{WS_CHILD,L"WS_CHILD"},{WS_MINIMIZE,L"WS_MINIMIZE"},{WS_VISIBLE,L"WS_VISIBLE"},{WS_DISABLED,L"WS_DISABLED"},{WS_CLIPSIBLINGS,L"WS_CLIPSIBLINGS"},{WS_CLIPCHILDREN,L"WS_CLIPCHILDREN"},{WS_MAXIMIZE,L"WS_MAXIMIZE"},{WS_CAPTION,L"WS_CAPTION"},{WS_BORDER,L"WS_BORDER"},{WS_DLGFRAME,L"WS_DLGFRAME"},{WS_VSCROLL,L"WS_VSCROLL"},{WS_HSCROLL,L"WS_HSCROLL"},{WS_SYSMENU,L"WS_SYSMENU"},{WS_THICKFRAME,L"WS_THICKFRAME"},{WS_GROUP,L"WS_GROUP"},{WS_TABSTOP,L"WS_TABSTOP"},{WS_MINIMIZEBOX,L"WS_MINIMIZEBOX"},{WS_MAXIMIZEBOX,L"WS_MAXIMIZEBOX"}};
    static constexpr Flag ex[]{{WS_EX_DLGMODALFRAME,L"WS_EX_DLGMODALFRAME"},{WS_EX_NOPARENTNOTIFY,L"WS_EX_NOPARENTNOTIFY"},{WS_EX_TOPMOST,L"WS_EX_TOPMOST"},{WS_EX_ACCEPTFILES,L"WS_EX_ACCEPTFILES"},{WS_EX_TRANSPARENT,L"WS_EX_TRANSPARENT"},{WS_EX_MDICHILD,L"WS_EX_MDICHILD"},{WS_EX_TOOLWINDOW,L"WS_EX_TOOLWINDOW"},{WS_EX_WINDOWEDGE,L"WS_EX_WINDOWEDGE"},{WS_EX_CLIENTEDGE,L"WS_EX_CLIENTEDGE"},{WS_EX_CONTEXTHELP,L"WS_EX_CONTEXTHELP"},{WS_EX_RIGHT,L"WS_EX_RIGHT"},{WS_EX_RTLREADING,L"WS_EX_RTLREADING"},{WS_EX_LEFTSCROLLBAR,L"WS_EX_LEFTSCROLLBAR"},{WS_EX_CONTROLPARENT,L"WS_EX_CONTROLPARENT"},{WS_EX_STATICEDGE,L"WS_EX_STATICEDGE"},{WS_EX_APPWINDOW,L"WS_EX_APPWINDOW"},{WS_EX_LAYERED,L"WS_EX_LAYERED"},{WS_EX_NOINHERITLAYOUT,L"WS_EX_NOINHERITLAYOUT"},{WS_EX_NOREDIRECTIONBITMAP,L"WS_EX_NOREDIRECTIONBITMAP"},{WS_EX_LAYOUTRTL,L"WS_EX_LAYOUTRTL"},{WS_EX_COMPOSITED,L"WS_EX_COMPOSITED"},{WS_EX_NOACTIVATE,L"WS_EX_NOACTIVATE"}};
    auto const* flags = extended ? ex : normal;
    const auto count = extended ? std::size(ex) : std::size(normal);
    std::wstring result = hex_value(static_cast<std::uintptr_t>(value)) + L"\n";
    bool any = false;
    for (std::size_t i = 0; i < count; ++i) if ((value & flags[i].mask) == flags[i].mask) {
        if (any) result += L" | "; result += flags[i].name; any = true;
    }
    if (!any) result += L"(flag yok)";
    return result;
}

std::wstring details_text(WindowRecord const& r) {
    const LONG width = r.rect.right - r.rect.left, height = r.rect.bottom - r.rect.top;
    std::wstringstream s;
    s << L"Pencere başlığı: " << (r.title.empty() ? L"(başlık yok)" : r.title)
      << L"\nSüreç: " << file_name(r.path)
      << L"\nGörüntü yolu: " << (r.path.empty() ? L"Erişilemiyor" : r.path)
      << L"\nSüreç kimliği (PID): " << r.pid << L"    İş parçacığı kimliği (TID): " << r.tid
      << L"\nPencere tanıtıcısı (HWND): " << hex_value(reinterpret_cast<std::uintptr_t>(r.hwnd))
      << L"\nPencere sınıfı: " << (r.className.empty() ? L"Bilinmiyor" : r.className)
      << L"\nDurum: " << window_state(r) << L"    Etkin: " << (r.enabled ? L"Evet" : L"Hayır")
      << L"\nKonum: " << r.rect.left << L", " << r.rect.top
      << L"    Boyut: " << width << L" × " << height
      << L"\nÜst pencere (Parent HWND): " << hex_value(reinterpret_cast<std::uintptr_t>(r.parent))
      << L"    Sahip (Owner HWND): " << hex_value(reinterpret_cast<std::uintptr_t>(r.owner))
      << L"\nSahipli: " << (r.owned ? L"Evet" : L"Hayır") << L"    Araç penceresi: " << (r.tool ? L"Evet" : L"Hayır")
      << L"    Üstte tutulan: " << (r.topmost ? L"Evet" : L"Hayır")
      << L"\nKatmanlı: " << (r.layered ? L"Evet" : L"Hayır") << L"    Etkinleştirme dışı: " << (r.noActivate ? L"Evet" : L"Hayır")
      << L"    Uygulama penceresi: " << (r.appWindow ? L"Evet" : L"Hayır")
      << L"\nPencere stili / WS_*: " << style_flags(r.style, false)
      << L"\nGenişletilmiş stil / WS_EX_*: " << style_flags(r.exStyle, true);
    return s.str();
}

controls::TextBlock text_block(std::wstring const& text, double size = 13, bool muted = false) {
    controls::TextBlock t; t.Text(text); t.FontSize(size); t.TextTrimming(xaml::TextTrimming::CharacterEllipsis);
    if (muted) t.Opacity(0.68);
    return t;
}

struct Options { bool hidden{}, zeroSize{}, noTitle{}, owned{}, tool{}; int refreshSeconds{2}; };

struct SearchTerm { std::wstring field, value; bool negate{}; };

std::vector<SearchTerm> parse_search(std::wstring_view query) {
    std::vector<SearchTerm> terms;
    std::wstring token;
    bool quoted = false;
    auto flush = [&] {
        if (token.empty()) return;
        SearchTerm term;
        if (token.front() == L'-' && token.size() > 1) { term.negate = true; token.erase(token.begin()); }
        const auto colon = token.find(L':');
        if (colon != std::wstring::npos) {
            auto field = lower(token.substr(0, colon));
            if (field == L"pid" || field == L"name" || field == L"process" || field == L"exe" || field == L"title" ||
                field == L"path" || field == L"class" || field == L"hwnd" || field == L"state" || field == L"visible") {
                term.field = std::move(field);
                term.value = lower(token.substr(colon + 1));
            }
        }
        if (term.field.empty()) term.value = lower(token);
        if (!term.value.empty()) terms.emplace_back(std::move(term));
        token.clear();
    };
    for (wchar_t c : query) {
        if (c == L'"') { quoted = !quoted; continue; }
        if (iswspace(c) && !quoted) flush();
        else token.push_back(c);
    }
    flush();
    return terms;
}

bool search_matches(WindowRecord const& r, std::vector<SearchTerm> const& terms) {
    for (const auto& term : terms) {
        bool match = false;
        if (term.field.empty()) match = r.allSearch.find(term.value) != std::wstring::npos;
        else if (term.field == L"pid") match = r.pidSearch == term.value;
        else if (term.field == L"name" || term.field == L"process" || term.field == L"exe") match = r.processSearch.find(term.value) != std::wstring::npos;
        else if (term.field == L"title") match = r.titleSearch.find(term.value) != std::wstring::npos;
        else if (term.field == L"path") match = r.pathSearch.find(term.value) != std::wstring::npos;
        else if (term.field == L"class") match = r.classSearch.find(term.value) != std::wstring::npos;
        else if (term.field == L"hwnd") match = r.hwndSearch.find(term.value) != std::wstring::npos;
        else if (term.field == L"state") {
            const auto state = lower(window_state(r));
            match = state.find(term.value) != std::wstring::npos ||
                (term.value == L"gizli" && (state == L"hidden" || state == L"cloaked")) ||
                (term.value == L"görünür" && state == L"visible") ||
                (term.value == L"küçültülmüş" && state == L"minimized") ||
                (term.value == L"büyütülmüş" && state == L"maximized");
        }
        else if (term.field == L"visible") match = (term.value == L"true" || term.value == L"yes" || term.value == L"1") == r.visible;
        if (term.negate ? match : !match) return false;
    }
    return true;
}

std::filesystem::path settings_path() {
    wchar_t* local = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &local)) && local) {
        std::filesystem::path result = std::filesystem::path(local) / L"OWinLister" / L"settings.ini";
        CoTaskMemFree(local);
        return result;
    }
    return std::filesystem::temp_directory_path() / L"OWinLister-settings.ini";
}

Options load_options() noexcept {
    Options options;
    try {
        std::wifstream in(settings_path());
        std::wstring key; int value{};
        while (in >> key >> value) {
            if (key == L"hidden") options.hidden = value != 0;
            else if (key == L"zeroSize") options.zeroSize = value != 0;
            else if (key == L"noTitle") options.noTitle = value != 0;
            else if (key == L"owned") options.owned = value != 0;
            else if (key == L"tool") options.tool = value != 0;
            else if (key == L"refreshSeconds" && (value == 1 || value == 2 || value == 3 || value == 5 || value == 10)) options.refreshSeconds = value;
        }
    } catch (...) { Diagnostics::instance().write(L"WARN", L"Could not read saved options; using defaults."); }
    return options;
}

void save_options(Options const& options) noexcept {
    try {
        const auto path = settings_path();
        std::filesystem::create_directories(path.parent_path());
        std::wofstream out(path, std::ios::trunc);
        if (!out) throw std::runtime_error("settings file unavailable");
        out << L"hidden " << options.hidden << L'\n' << L"zeroSize " << options.zeroSize << L'\n'
            << L"noTitle " << options.noTitle << L'\n' << L"owned " << options.owned << L'\n'
            << L"tool " << options.tool << L'\n' << L"refreshSeconds " << options.refreshSeconds << L'\n';
    } catch (...) { Diagnostics::instance().write(L"WARN", L"Could not save options."); }
}

struct App : xaml::ApplicationT<App, xaml::Markup::IXamlMetadataProvider> {
    App() {
        xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider::Initialize();
        metadataProvider_ = xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider();
    }

    xaml::Markup::IXamlType GetXamlType(winrt::Windows::UI::Xaml::Interop::TypeName const& type) { return metadataProvider_.GetXamlType(type); }
    xaml::Markup::IXamlType GetXamlType(winrt::hstring const& name) { return metadataProvider_.GetXamlType(name); }
    winrt::com_array<xaml::Markup::XmlnsDefinition> GetXmlnsDefinitions() { return metadataProvider_.GetXmlnsDefinitions(); }

    void OnLaunched(xaml::LaunchActivatedEventArgs const&) {
        Resources().MergedDictionaries().Append(controls::XamlControlsResources());
        debug_log(L"OnLaunched: creating window.");
        window_ = xaml::Window();
        window_.Title(L"OsderdaSoftware Window Lister");
        options_ = load_options();
        debug_log(L"OnLaunched: building controls.");
        build_ui();
        debug_log(L"OnLaunched: controls built; first enumeration.");
        refresh();
        debug_log(L"OnLaunched: enumeration finished; starting timer.");
        timer_ = xaml::DispatcherTimer();
        timer_.Interval(std::chrono::seconds(options_.refreshSeconds));
        timer_.Tick([this](auto&&, auto&&) { refresh(); });
        timer_.Start();
        fadeTimer_ = xaml::DispatcherTimer();
        fadeTimer_.Interval(std::chrono::milliseconds(100));
        fadeTimer_.Tick([this](auto&&, auto&&) { update_event_fades(); });
        fadeTimer_.Start();
        debug_log(L"OnLaunched: activating window.");
        window_.Activate();
        debug_log(L"OnLaunched: activation returned.");
    }

private:
    xaml::Markup::IXamlMetadataProvider metadataProvider_{nullptr};

    void build_ui() {
        auto root = controls::Grid();
        root.Padding({20, 18, 20, 14});
        root.Background(solid(0xFF17151D));
        root.RequestedTheme(xaml::ElementTheme::Dark);
        root.KeyDown([this](auto&&, xaml::Input::KeyRoutedEventArgs const& e) {
            const bool controlDown = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (e.Key() == winrt::Windows::System::VirtualKey::F5) { refresh(); e.Handled(true); }
            else if (controlDown && e.Key() == winrt::Windows::System::VirtualKey::F) { search_.Focus(xaml::FocusState::Programmatic); e.Handled(true); }
            else if (controlDown && e.Key() == winrt::Windows::System::VirtualKey::E) { export_csv(); e.Handled(true); }
        });
        root.RowDefinitions().Append(controls::RowDefinition()); root.RowDefinitions().GetAt(0).Height(xaml::GridLengthHelper::FromPixels(84));
        root.RowDefinitions().Append(controls::RowDefinition()); root.RowDefinitions().GetAt(1).Height(xaml::GridLengthHelper::FromPixels(92));
        root.RowDefinitions().Append(controls::RowDefinition());
        root.RowDefinitions().Append(controls::RowDefinition()); root.RowDefinitions().GetAt(3).Height(xaml::GridLengthHelper::FromPixels(36));

        auto top = controls::Grid(); top.RowDefinitions().Append(controls::RowDefinition()); top.RowDefinitions().Append(controls::RowDefinition());
        auto actions = controls::StackPanel(); actions.Orientation(controls::Orientation::Horizontal); actions.Spacing(8); actions.HorizontalAlignment(xaml::HorizontalAlignment::Left);
        auto refreshButton = controls::Button(); refreshButton.Content(winrt::box_value(L"refresh"));
        refreshButton.Click([this](auto&&, auto&&) { refresh(); });
        auto optionsButton = controls::Button(); optionsButton.Content(winrt::box_value(L"ayarlar"));
        optionsButton.Click([this](auto&&, auto&&) { show_options(); });
        auto exportButton = controls::Button(); exportButton.Content(winrt::box_value(L"CSV Data Export"));
        exportButton.Click([this](auto&&, auto&&) { export_csv(); });
        closeButton_ = controls::Button(); closeButton_.Content(winrt::box_value(L"Seçileni kapat")); closeButton_.IsEnabled(false);
        closeButton_.Click([this](auto&&, auto&&) { close_selected(); });
        actions.Children().Append(refreshButton); actions.Children().Append(optionsButton); actions.Children().Append(exportButton); actions.Children().Append(closeButton_);
        top.Children().Append(titleBlock_ = text_block(L"Osderda Software  / Window Lister  ", 24));
        controls::Grid::SetRow(actions, 1); top.Children().Append(actions);
        controls::Grid::SetRow(top, 0); root.Children().Append(top);

        auto toolbar = controls::Grid(); toolbar.RowDefinitions().Append(controls::RowDefinition());
        toolbar.RowDefinitions().Append(controls::RowDefinition()); toolbar.RowDefinitions().GetAt(1).Height(xaml::GridLengthHelper::FromPixels(38));
        toolbar.VerticalAlignment(xaml::VerticalAlignment::Center); toolbar.RowSpacing(4);
        search_ = controls::TextBox(); search_.PlaceholderText(L"PID, name, başlık veya sınıf ara…  pid:1234  name:chrome  class:Chrome_WidgetWin_1");
        search_.MinWidth(160);
        search_.TextChanged([this](auto&&, auto&&) { render_rows(); });
        filter_ = controls::ComboBox(); filter_.Items().Append(winrt::box_value(L"Tüm pencereler")); filter_.Items().Append(winrt::box_value(L"Yalnızca görünür")); filter_.Items().Append(winrt::box_value(L"Yalnızca gizli")); filter_.SelectedIndex(0);
        filter_.SelectionChanged([this](auto&&, auto&&) { render_rows(); });
        sort_ = controls::ComboBox();
        for (auto const& label : {L"Başlık A–Z", L"Başlık Z–A", L"Süreç A–Z", L"PID ↑", L"PID ↓", L"Boyut ↓", L"Boyut ↑", L"En yeni", L"En son kapanan"}) sort_.Items().Append(winrt::box_value(label));
        sort_.SelectedIndex(0);
        sort_.SelectionChanged([this](auto&&, auto&&) {
            render_rows();
        });
        auto searchPanel = controls::Grid(); searchPanel.ColumnDefinitions().Append(controls::ColumnDefinition());
        searchPanel.ColumnDefinitions().Append(controls::ColumnDefinition()); searchPanel.ColumnDefinitions().GetAt(1).Width(xaml::GridLengthHelper::FromPixels(42));
        auto clearSearch = controls::Button(); clearSearch.Content(winrt::box_value(L"×")); clearSearch.Click([this](auto&&, auto&&) { search_.Text(L""); search_.Focus(xaml::FocusState::Programmatic); });
        searchPanel.Children().Append(search_); controls::Grid::SetColumn(clearSearch, 1); searchPanel.Children().Append(clearSearch);
        toolbar.Children().Append(searchPanel);
        auto filterBar = controls::StackPanel(); filterBar.Orientation(controls::Orientation::Horizontal); filterBar.Spacing(10);
        filter_.MinWidth(170); sort_.MinWidth(210);
        filterBar.Children().Append(filter_); filterBar.Children().Append(sort_);
        controls::Grid::SetRow(filterBar, 1); toolbar.Children().Append(filterBar);
        controls::Grid::SetRow(toolbar, 1); root.Children().Append(toolbar);

        listPanel_ = controls::StackPanel(); listPanel_.Spacing(4);
        auto listArea = controls::Grid(); listArea.RowDefinitions().Append(controls::RowDefinition());
        listArea.RowDefinitions().GetAt(0).Height(xaml::GridLengthHelper::FromPixels(38)); listArea.RowDefinitions().Append(controls::RowDefinition());
        auto header = controls::Grid();
        for (int i = 0; i < 7; ++i) header.ColumnDefinitions().Append(controls::ColumnDefinition());
        header.ColumnDefinitions().GetAt(1).Width(xaml::GridLengthHelper::FromPixels(170));
        header.ColumnDefinitions().GetAt(2).Width(xaml::GridLengthHelper::FromPixels(92));
        header.ColumnDefinitions().GetAt(3).Width(xaml::GridLengthHelper::FromPixels(170));
        header.ColumnDefinitions().GetAt(4).Width(xaml::GridLengthHelper::FromPixels(115));
        header.ColumnDefinitions().GetAt(5).Width(xaml::GridLengthHelper::FromPixels(190));
        header.ColumnDefinitions().GetAt(6).Width(xaml::GridLengthHelper::FromPixels(210));
        const std::array<std::wstring, 7> headers{L"Pencere başlığı", L"Süreç", L"PID", L"Boyut", L"Durum", L"WS stili", L"WS_EX stili"};
        for (std::uint32_t i = 0; i < headers.size(); ++i) {
            auto button = controls::Button(); button.Content(winrt::box_value(headers[i])); button.HorizontalAlignment(xaml::HorizontalAlignment::Stretch);
            button.Click([this, i](auto&&, auto&&) {
                const int mode = i == 0 ? (sort_.SelectedIndex() == 0 ? 1 : 0) : i == 1 ? 2 : i == 2 ? (sort_.SelectedIndex() == 3 ? 4 : 3) : i == 3 ? (sort_.SelectedIndex() == 5 ? 6 : 5) : 0;
                sort_.SelectedIndex(mode); render_rows();
            });
            controls::Grid::SetColumn(button, i); header.Children().Append(button);
        }
        listArea.Children().Append(header);
        listScroll_ = controls::ScrollViewer(); listScroll_.Background(solid(0xFF201D27));
        listScroll_.BorderBrush(solid(0xFF37313F)); listScroll_.BorderThickness({1, 1, 1, 1});
        listScroll_.Padding({4, 4, 4, 4}); listScroll_.Content(listPanel_);
        controls::Grid::SetRow(listScroll_, 1); listArea.Children().Append(listScroll_);
        controls::Grid::SetRow(listArea, 2); root.Children().Append(listArea);

        auto status = controls::Grid();
        status.ColumnDefinitions().Append(controls::ColumnDefinition());
        status.ColumnDefinitions().Append(controls::ColumnDefinition());
        status.ColumnDefinitions().GetAt(1).Width(xaml::GridLengthHelper::FromValueAndType(0, xaml::GridUnitType::Auto));
        status.ColumnSpacing(12);

        statusBlock_ = text_block(L"Ready", 12, true);
        statusBlock_.TextTrimming(xaml::TextTrimming::CharacterEllipsis);
        statusBlock_.VerticalAlignment(xaml::VerticalAlignment::Center);  

        auto logButton = controls::HyperlinkButton();
        logButton.Content(winrt::box_value(L"logss"));
        logButton.VerticalAlignment(xaml::VerticalAlignment::Center);
        logButton.Padding(xaml::ThicknessHelper::FromLengths(4, 0, 4, 0));
         
        controls::Grid::SetColumn(logButton, 1);

        logButton.Click([this](auto&&, auto&&) {
            const auto folder = Diagnostics::instance().path();
            const auto dir = std::filesystem::path(folder).parent_path().wstring();
            ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            });

        status.Children().Append(statusBlock_);
        status.Children().Append(logButton);
        controls::Grid::SetRow(status, 3);
        root.Children().Append(status);

        window_.Content(root);
        debug_log(L"UI: content assigned; resizing window.");
        window_.AppWindow().Resize({1280, 820});
        debug_log(L"UI: window resized.");
    }

    bool include(WindowRecord const& r) const {
        if (!options_.hidden && !r.visible) return false;
        const LONG width = r.rect.right - r.rect.left, height = r.rect.bottom - r.rect.top;
        if (!options_.zeroSize && width == 0 && height == 0) return false;
        if (!options_.noTitle && r.title.empty()) return false;
        if (!options_.owned && r.owned) return false;
        if (!options_.tool && r.tool) return false;
        const auto mode = filter_.SelectedIndex();
        if (mode == 1 && !r.visible) return false;
        if (mode == 2 && r.visible) return false;
        return search_matches(r, searchTerms_);
    }

    void refresh(bool forceRender = false) {
        bool expected = false;
        if (!refreshing_.compare_exchange_strong(expected, true)) return;
        try {
            if (scanWorker_.joinable()) scanWorker_.join();
            auto cache = pathCache_;
            scanWorker_ = std::thread([this, forceRender, cache = std::move(cache)]() mutable {
              try {
                std::vector<WindowRecord> fresh; fresh.reserve(256);
                std::unordered_map<DWORD, std::wstring> nextPathCache = std::move(cache); nextPathCache.reserve(nextPathCache.size() + 32);
                EnumContext context{&fresh, &nextPathCache}; SetLastError(ERROR_SUCCESS);
                if (!EnumWindows(enum_callback, reinterpret_cast<LPARAM>(&context))) {
                    const DWORD err = GetLastError(); if (err != ERROR_SUCCESS) Diagnostics::instance().write(L"WARN", L"EnumWindows: " + error_text(err));
                }
                window_.DispatcherQueue().TryEnqueue([this, forceRender, fresh = std::move(fresh), cache = std::move(nextPathCache)]() mutable {
                    apply_scan(std::move(fresh), std::move(cache), forceRender);
                });
              } catch (...) {
                Diagnostics::instance().write(L"ERROR", L"Background window scan failed.");
                window_.DispatcherQueue().TryEnqueue([this] { refreshing_.store(false); });
              }
            });
        } catch (...) {
            refreshing_.store(false);
            Diagnostics::instance().write(L"ERROR", L"Could not start background window scan.");
        }
    }

    void apply_scan(std::vector<WindowRecord> fresh, std::unordered_map<DWORD, std::wstring> nextPathCache, bool forceRender) {
        try {
            const bool unchanged = rows_.size() == fresh.size() && std::equal(rows_.begin(), rows_.end(), fresh.begin(), [](WindowRecord const& a, WindowRecord const& b) {
                return a.hwnd == b.hwnd && a.parent == b.parent && a.owner == b.owner && a.pid == b.pid && a.tid == b.tid && a.title == b.title && a.path == b.path && a.className == b.className &&
                    a.rect.left == b.rect.left && a.rect.top == b.rect.top && a.rect.right == b.rect.right && a.rect.bottom == b.rect.bottom &&
                    a.style == b.style && a.exStyle == b.exStyle && a.visible == b.visible && a.enabled == b.enabled && a.iconic == b.iconic &&
                    a.zoomed == b.zoomed && a.cloaked == b.cloaked && a.owned == b.owned && a.tool == b.tool && a.topmost == b.topmost &&
                    a.layered == b.layered && a.noActivate == b.noActivate && a.appWindow == b.appWindow;
            });
            std::unordered_map<HWND, std::chrono::steady_clock::time_point> nextSeen;
            nextSeen.reserve(fresh.size());
            const auto observedAt = std::chrono::steady_clock::now();
            for (auto& row : fresh) {
                const auto previous = firstSeen_.find(row.hwnd);
                row.newEvent = previous == firstSeen_.end();
                row.firstSeen = previous == firstSeen_.end() ? observedAt : previous->second;
                nextSeen.emplace(row.hwnd, row.firstSeen);
            }
            const auto closedCount = rows_.size() > fresh.size() ? rows_.size() - fresh.size() : 0;
            const auto newCount = fresh.size() > rows_.size() ? fresh.size() - rows_.size() : 0;
            for (const auto& oldRow : rows_) {
                if (std::none_of(fresh.begin(), fresh.end(), [&](const auto& item) { return item.hwnd == oldRow.hwnd; })) {
                    auto event = oldRow; event.closedEvent = true; event.firstSeen = observedAt;
                    recentEvents_.push_back(std::move(event));
                }
            }
            const auto oldEventCount = recentEvents_.size();
            std::erase_if(recentEvents_, [&](const auto& event) { return observedAt - event.firstSeen > std::chrono::seconds(8); });
            const bool expiredEvent = recentEvents_.size() != oldEventCount;
            rows_ = std::move(fresh);
            firstSeen_ = std::move(nextSeen);
            pathCache_ = std::move(nextPathCache);
            const bool fadingNew = std::any_of(rows_.begin(), rows_.end(), [&](const auto& row) { return observedAt - row.firstSeen < std::chrono::seconds(3); });
            if (unchanged && !forceRender && recentEvents_.empty() && !expiredEvent && !fadingNew) update_status();
            else render_rows();
            if (newCount || closedCount)
                debug_log(L"Liste farkı: +" + std::to_wstring(newCount) + L" yeni, -" + std::to_wstring(closedCount) + L" kapanan.");
#ifdef OWINLISTER_DEBUG
            Diagnostics::instance().write(L"INFO", L"Wind scan finished: " + std::to_wstring(rows_.size()) + L" Windows.");
#endif
        } catch (std::exception const& e) {
            std::wstring msg = L"Refresh failed: ";
            for (const char* p = e.what(); *p; ++p) msg.push_back(static_cast<wchar_t>(*p));
            Diagnostics::instance().write(L"ERROR", msg);
        } catch (...) { Diagnostics::instance().write(L"ERROR", L"Refresh failed with an unknown error."); }
        refreshing_.store(false);
    }

    media::SolidColorBrush event_background(WindowRecord const& r, std::chrono::steady_clock::time_point now) {
        constexpr std::uint32_t baseR = 32, baseG = 29, baseB = 39;
        const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(now - r.firstSeen).count();
        if ((!r.newEvent && !r.closedEvent) || age >= 3000) return solid(0xFF201D27);
        const double factor = 1.0 - std::clamp(static_cast<double>(age) / 3000.0, 0.0, 1.0);
        const std::uint32_t startR = r.closedEvent ? 164u : 111u;
        const std::uint32_t startG = r.closedEvent ? 48u : 67u;
        const std::uint32_t startB = r.closedEvent ? 61u : 139u;
        const auto mix = [factor](std::uint32_t base, std::uint32_t start) { return base + static_cast<std::uint32_t>((start - base) * factor); };
        return solid(0xFF000000u | (mix(baseR, startR) << 16) | (mix(baseG, startG) << 8) | mix(baseB, startB));
    }

    controls::Grid make_row(WindowRecord const& r) {
        auto row = controls::Grid(); row.Padding({12, 10, 12, 10}); row.ColumnSpacing(12);
        row.CornerRadius({8, 8, 8, 8});
        row.Tag(winrt::box_value(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(r.hwnd))));
        row.Tapped([this, hwnd = r.hwnd](auto&&, xaml::Input::TappedRoutedEventArgs const&) { select_row(hwnd); });
        row.DoubleTapped([this, hwnd = r.hwnd](auto&&, xaml::Input::DoubleTappedRoutedEventArgs const&) {
            select_row(hwnd);
            const auto found = std::find_if(displayed_.begin(), displayed_.end(), [hwnd](const auto& rec) { return rec.hwnd == hwnd; });
            if (found != displayed_.end()) show_details(*found);
        });
        row.RightTapped([this, hwnd = r.hwnd](auto&&, xaml::Input::RightTappedRoutedEventArgs const&) { select_row(hwnd); });
        auto menu = controls::MenuFlyout();
        const std::array<std::pair<std::wstring, int>, 9> actions{{{L"Öne getir\tF2",0},{L"Seçilen pencereleri kapat\tF6",1},{L"Seçilenleri gizle\tF7",2},{L"Seçilenleri göster\tF8",3},{L"Üstte tutmayı değiştir\tF9",4},{L"Küçült\tCtrl+F2",5},{L"Büyüt\tCtrl+F3",6},{L"Ortala\tCtrl+F6",7},{L"Seçilenleri kopyala\tCtrl+C",8}}};
        for (const auto& [label, command] : actions) {
            auto item = controls::MenuFlyoutItem(); item.Text(label);
            item.Click([this, command](auto&&, auto&&) { run_window_command(command); });
            menu.Items().Append(item);
        }
        menu.Items().Append(controls::MenuFlyoutSeparator());
        auto properties = controls::MenuFlyoutItem(); properties.Text(L"Özellikler\tAlt+Enter");
        properties.Click([this, hwnd = r.hwnd](auto&&, auto&&) {
            const auto found = std::find_if(displayed_.begin(), displayed_.end(), [hwnd](const auto& rec) { return rec.hwnd == hwnd; });
            if (found != displayed_.end()) show_details(*found);
        });
        menu.Items().Append(properties); row.ContextFlyout(menu);
        row.ColumnDefinitions().Append(controls::ColumnDefinition());
        row.ColumnDefinitions().Append(controls::ColumnDefinition()); row.ColumnDefinitions().GetAt(1).Width(xaml::GridLengthHelper::FromPixels(170));
        row.ColumnDefinitions().Append(controls::ColumnDefinition()); row.ColumnDefinitions().GetAt(2).Width(xaml::GridLengthHelper::FromPixels(92));
        row.ColumnDefinitions().Append(controls::ColumnDefinition()); row.ColumnDefinitions().GetAt(3).Width(xaml::GridLengthHelper::FromPixels(170));
        row.ColumnDefinitions().Append(controls::ColumnDefinition()); row.ColumnDefinitions().GetAt(4).Width(xaml::GridLengthHelper::FromPixels(115));
        const LONG w = r.rect.right - r.rect.left, h = r.rect.bottom - r.rect.top;
        auto titleCell = controls::Grid(); titleCell.ColumnDefinitions().Append(controls::ColumnDefinition());
        titleCell.ColumnDefinitions().Append(controls::ColumnDefinition()); titleCell.ColumnDefinitions().GetAt(0).Width(xaml::GridLengthHelper::FromPixels(34));
        auto iconPath = icon_png_for(r.path);
        if (!iconPath.empty()) {
            std::replace(iconPath.begin(), iconPath.end(), L'\\', L'/');
            auto image = controls::Image(); image.Width(24); image.Height(24); image.VerticalAlignment(xaml::VerticalAlignment::Center);
            auto bitmap = media::Imaging::BitmapImage(); bitmap.UriSource(winrt::Windows::Foundation::Uri(L"file:///" + iconPath)); image.Source(bitmap);
            titleCell.Children().Append(image);
        }
        auto titleText = text_block((r.closedEvent ? L"KAPANDI  ·  " : L"") + (r.title.empty() ? L"(başlık yok)" : r.title));
        titleText.VerticalAlignment(xaml::VerticalAlignment::Center); controls::Grid::SetColumn(titleText, 1); titleCell.Children().Append(titleText);
        std::vector<controls::TextBlock> cells{
            text_block(file_name(r.path), 12, true), text_block(std::to_wstring(r.pid), 12),
            text_block(std::to_wstring(w) + L" × " + std::to_wstring(h), 12), text_block(r.closedEvent ? L"Kapandı" : window_state(r), 12),
            text_block(style_flags(r.style, false), 10, true), text_block(style_flags(r.exStyle, true), 10, true)};
        row.ColumnDefinitions().Append(controls::ColumnDefinition()); row.ColumnDefinitions().GetAt(5).Width(xaml::GridLengthHelper::FromPixels(190));
        row.ColumnDefinitions().Append(controls::ColumnDefinition()); row.ColumnDefinitions().GetAt(6).Width(xaml::GridLengthHelper::FromPixels(210));
        row.Children().Append(titleCell);
        for (std::uint32_t i = 0; i < cells.size(); ++i) { controls::Grid::SetColumn(cells[i], i + 1); row.Children().Append(cells[i]); }
        row.Background(event_background(r, std::chrono::steady_clock::now()));
        return row;
    }

    void render_rows() {
        if (!listPanel_) return;
        debug_log(L"Rendering filtered list.");
        searchTerms_ = parse_search(search_.Text().c_str());
        std::vector<WindowRecord> desired;
        for (const auto& r : rows_) {
            if (!include(r)) continue;
            auto visibleRecord = r;
            if (auto it = firstSeen_.find(r.hwnd); it != firstSeen_.end()) visibleRecord.firstSeen = it->second;
            desired.push_back(std::move(visibleRecord));
        }
        const auto now = std::chrono::steady_clock::now();
        for (const auto& event : recentEvents_) {
            if (now - event.firstSeen <= std::chrono::seconds(8) && search_matches(event, searchTerms_)) desired.push_back(event);
        }
        const auto sortMode = sort_ ? sort_.SelectedIndex() : 0;
        std::stable_sort(desired.begin(), desired.end(), [sortMode](const auto& a, const auto& b) {
            const auto areaA = static_cast<std::int64_t>(a.rect.right-a.rect.left) * (a.rect.bottom-a.rect.top);
            const auto areaB = static_cast<std::int64_t>(b.rect.right-b.rect.left) * (b.rect.bottom-b.rect.top);
            switch (sortMode) {
            case 1: return a.titleSearch > b.titleSearch;
            case 2: return a.processSearch < b.processSearch;
            case 3: return a.pid < b.pid;
            case 4: return a.pid > b.pid;
            case 5: return areaA > areaB;
            case 6: return areaA < areaB;
            case 7: return a.firstSeen > b.firstSeen;
            case 8:
                if (a.closedEvent != b.closedEvent) return a.closedEvent;
                return a.firstSeen > b.firstSeen;
            default: return a.titleSearch < b.titleSearch;
            }
        });
        std::unordered_map<HWND, std::size_t> oldPositions;
        for (std::size_t i = 0; i < listPanel_.Children().Size(); ++i) {
            auto element = listPanel_.Children().GetAt(static_cast<std::uint32_t>(i)).as<xaml::FrameworkElement>();
            oldPositions[reinterpret_cast<HWND>(winrt::unbox_value<std::uint64_t>(element.Tag()))] = i;
        }
        std::unordered_set<HWND> wanted;
        for (const auto& record : desired) wanted.insert(record.hwnd);
        std::unordered_map<HWND, WindowRecord> previousRecords;
        for (const auto& previous : displayed_) previousRecords.emplace(previous.hwnd, previous);
        for (std::int64_t i = static_cast<std::int64_t>(listPanel_.Children().Size()) - 1; i >= 0; --i) {
            auto element = listPanel_.Children().GetAt(static_cast<std::uint32_t>(i)).as<xaml::FrameworkElement>();
            const auto hwnd = reinterpret_cast<HWND>(winrt::unbox_value<std::uint64_t>(element.Tag()));
            if (!wanted.contains(hwnd)) listPanel_.Children().RemoveAt(static_cast<std::uint32_t>(i));
        }
        displayed_.clear(); displayed_.reserve(desired.size());
        for (std::uint32_t i = 0; i < desired.size(); ++i) {
            const auto& record = desired[i]; displayed_.push_back(record);
            const auto wantedHwnd = record.hwnd;
            std::uint32_t existing = listPanel_.Children().Size();
            for (std::uint32_t j = 0; j < listPanel_.Children().Size(); ++j) {
                auto element = listPanel_.Children().GetAt(j).as<xaml::FrameworkElement>();
                if (reinterpret_cast<HWND>(winrt::unbox_value<std::uint64_t>(element.Tag())) == wantedHwnd) { existing = j; break; }
            }
            if (existing == listPanel_.Children().Size()) {
            auto item = make_row(record); item.Tag(winrt::box_value(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(wantedHwnd))));
                listPanel_.Children().InsertAt(std::min(i, listPanel_.Children().Size()), item);
            } else {
                if (existing != i) {
                    auto retained = listPanel_.Children().GetAt(existing);
                    listPanel_.Children().RemoveAt(existing);
                    listPanel_.Children().InsertAt(std::min(i, listPanel_.Children().Size()), retained);
                    existing = i;
                }
                const auto old = previousRecords.find(wantedHwnd);
                const bool changed = old == previousRecords.end() || old->second.title != record.title || old->second.path != record.path ||
                    old->second.pid != record.pid || old->second.rect.left != record.rect.left || old->second.rect.top != record.rect.top ||
                    old->second.rect.right != record.rect.right || old->second.rect.bottom != record.rect.bottom || old->second.style != record.style ||
                    old->second.exStyle != record.exStyle || old->second.closedEvent != record.closedEvent;
                if (changed) {
                    auto item = make_row(record); item.Tag(winrt::box_value(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(wantedHwnd))));
                    listPanel_.Children().SetAt(existing, item);
                }
            }
        }
        update_status();
    }

    void update_status() {
        statusBlock_.Text(std::to_wstring(displayed_.size()) + L" gösteriliyor  ·  " + std::to_wstring(rows_.size()) + L" tarandı");
    }

    void update_event_fades() {
        const auto now = std::chrono::steady_clock::now();
        for (std::uint32_t i = 0; i < listPanel_.Children().Size(); ++i) {
            auto element = listPanel_.Children().GetAt(i).as<controls::Grid>();
            const auto hwnd = reinterpret_cast<HWND>(winrt::unbox_value<std::uint64_t>(element.Tag()));
            const auto rec = std::find_if(displayed_.begin(), displayed_.end(), [hwnd](const auto& value) { return value.hwnd == hwnd; });
            if (rec == displayed_.end()) continue;
            if (rec->newEvent || rec->closedEvent) {
                const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(now - rec->firstSeen).count();
                element.Background(event_background(*rec, now));
                if (rec->newEvent && age >= 3000) rec->newEvent = false;
            }
        }
        const auto before = recentEvents_.size();
        std::erase_if(recentEvents_, [&](const auto& event) { return now - event.firstSeen >= std::chrono::seconds(8); });
        if (recentEvents_.size() != before) render_rows();
    }

    void select_row(HWND hwnd) {
        const bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (!control) selectedWindows_.clear();
        if (control && selectedWindows_.contains(hwnd)) selectedWindows_.erase(hwnd);
        else selectedWindows_.insert(hwnd);
        selectedHwnd_ = hwnd; closeButton_.IsEnabled(!selectedWindows_.empty());
        for (std::uint32_t i = 0; i < listPanel_.Children().Size(); ++i) {
            auto item = listPanel_.Children().GetAt(i).as<controls::Grid>();
            const auto itemHwnd = reinterpret_cast<HWND>(winrt::unbox_value<std::uint64_t>(item.Tag()));
            item.BorderBrush(solid(selectedWindows_.contains(itemHwnd) ? 0xFF9C78C9 : 0x00000000));
            item.BorderThickness({1, 1, 1, 1});
        }
    }

    void close_selected() { run_window_command(1); }

    void run_window_command(int command) {
        if (selectedWindows_.empty() && selectedHwnd_) selectedWindows_.insert(selectedHwnd_);
        if (command == 8) {
            std::wstring text;
            for (const auto& rec : displayed_) if (selectedWindows_.contains(rec.hwnd)) text += details_text(rec) + L"\n\n";
            auto data = winrt::Windows::ApplicationModel::DataTransfer::DataPackage(); data.SetText(text);
            winrt::Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(data); return;
        }
        for (const auto hwnd : selectedWindows_) {
            if (!IsWindow(hwnd)) continue;
            switch (command) {
            case 0: ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); break;
            case 1: PostMessageW(hwnd, WM_CLOSE, 0, 0); break;
            case 2: ShowWindow(hwnd, SW_HIDE); break;
            case 3: ShowWindow(hwnd, SW_SHOW); break;
            case 4: SetWindowPos(hwnd, (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); break;
            case 5: ShowWindow(hwnd, SW_MINIMIZE); break;
            case 6: ShowWindow(hwnd, SW_MAXIMIZE); break;
            case 7: {
                RECT rect{}; if (!GetWindowRect(hwnd, &rect)) break;
                MONITORINFO mi{sizeof(mi)}; GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
                const int w = rect.right - rect.left, h = rect.bottom - rect.top;
                SetWindowPos(hwnd, nullptr, mi.rcWork.left + ((mi.rcWork.right-mi.rcWork.left)-w)/2,
                    mi.rcWork.top + ((mi.rcWork.bottom-mi.rcWork.top)-h)/2, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); break;
            }
            }
        }
        if (command == 1) statusBlock_.Text(L"Kapatma isteği gönderildi.");
        refresh(true);
    }

    winrt::fire_and_forget show_details(WindowRecord record) {
        controls::ContentDialog dialog;
        dialog.XamlRoot(window_.Content().as<xaml::FrameworkElement>().XamlRoot());
        dialog.Title(winrt::box_value(record.title.empty() ? L"Pencere ayrıntıları" : record.title));
        auto panel = controls::StackPanel(); panel.Spacing(8);
        std::vector<controls::TextBlock> valueBlocks;
        const std::vector<std::pair<std::wstring, std::wstring>> fields{
            {L"Pencere başlığı", record.title.empty() ? L"(Başlıksız)" : record.title}, {L"Süreç adı", file_name(record.path)},
            {L"PID", std::to_wstring(record.pid)}, {L"Sınıf", record.className},
            {L"HWND", hex_value(reinterpret_cast<std::uintptr_t>(record.hwnd))}, {L"Görüntü yolu", record.path},
            {L"Durum", window_state(record)}, {L"Konum / boyut", std::to_wstring(record.rect.left) + L", " + std::to_wstring(record.rect.top) + L"  ·  " + std::to_wstring(record.rect.right-record.rect.left) + L" × " + std::to_wstring(record.rect.bottom-record.rect.top)},
            {L"Pencere stili / WS_*", style_flags(record.style, false)}, {L"Genişletilmiş stil / WS_EX_*", style_flags(record.exStyle, true)}};
        for (const auto& [label, value] : fields) {
            auto row = controls::Grid(); row.ColumnDefinitions().Append(controls::ColumnDefinition());
            row.ColumnDefinitions().Append(controls::ColumnDefinition()); row.ColumnDefinitions().GetAt(1).Width(xaml::GridLengthHelper::FromValueAndType(0, xaml::GridUnitType::Auto));
            auto field = controls::StackPanel(); field.Spacing(3);
            field.Children().Append(text_block(label, 11, true));
            auto text = text_block(value, 13); text.TextWrapping(xaml::TextWrapping::Wrap); text.IsTextSelectionEnabled(true);
            text.MaxWidth(650); field.Children().Append(text);
            valueBlocks.push_back(text);
            auto copy = controls::Button(); copy.Content(winrt::box_value(L"Kopyala"));
            copy.Click([value, label, this](auto&&, auto&&) { auto data = winrt::Windows::ApplicationModel::DataTransfer::DataPackage(); data.SetText(value); winrt::Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(data); statusBlock_.Text(label + L" panoya kopyalandı."); });
            row.Children().Append(field); controls::Grid::SetColumn(copy, 1); row.Children().Append(copy); panel.Children().Append(row);
        }
        auto scroller = controls::ScrollViewer(); scroller.Content(panel); scroller.MaxHeight(580); scroller.MinWidth(420);
        dialog.Content(scroller); dialog.CloseButtonText(L"Kapat");
        xaml::DispatcherTimer detailTimer; detailTimer.Interval(std::chrono::milliseconds(250));
        detailTimer.Tick([hwnd = record.hwnd, valueBlocks](auto&&, auto&&) {
            if (!IsWindow(hwnd)) return;
            wchar_t title[32768]{}; GetWindowTextW(hwnd, title, static_cast<int>(std::size(title)));
            RECT rect{}; GetWindowRect(hwnd, &rect);
            const auto style = GetWindowLongPtrW(hwnd, GWL_STYLE), exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            WindowRecord current{}; current.visible = IsWindowVisible(hwnd) != FALSE; current.iconic = IsIconic(hwnd) != FALSE; current.zoomed = IsZoomed(hwnd) != FALSE;
            current.rect = rect; current.style = style; current.exStyle = exStyle;
            valueBlocks[0].Text(title[0] ? title : L"(Başlıksız)");
            valueBlocks[6].Text(window_state(current));
            valueBlocks[7].Text(std::to_wstring(rect.left) + L", " + std::to_wstring(rect.top) + L"  ·  " + std::to_wstring(rect.right - rect.left) + L" × " + std::to_wstring(rect.bottom - rect.top));
            valueBlocks[8].Text(style_flags(style, false)); valueBlocks[9].Text(style_flags(exStyle, true));
        });
        detailTimer.Start();
        try {
            co_await dialog.ShowAsync();
            detailTimer.Stop();
        } catch (winrt::hresult_error const& e) { Diagnostics::instance().write(L"WARN", L"Details dialog: " + std::wstring(e.message().c_str())); }
    }

    winrt::fire_and_forget show_options() {
        auto panel = controls::StackPanel(); panel.Spacing(10);
        auto hint = text_block(L"Listede gösterilecek üst düzey pencerele ayarları. Ayarlar kaydedilir.", 13, true); panel.Children().Append(hint);
        auto hidden = controls::CheckBox(); hidden.Content(winrt::box_value(L"Gizli pencereleri göster")); hidden.IsChecked(options_.hidden);
        auto zero = controls::CheckBox(); zero.Content(winrt::box_value(L"0 × 0 boyutlu pencereleri göster")); zero.IsChecked(options_.zeroSize);
        auto noTitle = controls::CheckBox(); noTitle.Content(winrt::box_value(L"Başlıksız pencereleri göster")); noTitle.IsChecked(options_.noTitle);
        auto owned = controls::CheckBox(); owned.Content(winrt::box_value(L"Sahipli / iletişim kutusu pencerelerini göster")); owned.IsChecked(options_.owned);
        auto tool = controls::CheckBox(); tool.Content(winrt::box_value(L"Araç pencerelerini göster")); tool.IsChecked(options_.tool);
        panel.Children().Append(hidden); panel.Children().Append(zero); panel.Children().Append(noTitle); panel.Children().Append(owned); panel.Children().Append(tool);
        auto interval = controls::ComboBox();
        for (auto const& label : {L"1 saniye", L"2 saniye", L"3 saniye", L"5 saniye", L"10 saniye"}) interval.Items().Append(winrt::box_value(label));
        interval.SelectedIndex(options_.refreshSeconds == 1 ? 0 : options_.refreshSeconds == 3 ? 2 : options_.refreshSeconds == 5 ? 3 : options_.refreshSeconds == 10 ? 4 : 1);
        auto intervalRow = controls::StackPanel(); intervalRow.Orientation(controls::Orientation::Horizontal); intervalRow.Spacing(12);
        intervalRow.Children().Append(text_block(L"Otomatik yenileme", 13)); intervalRow.Children().Append(interval); panel.Children().Append(intervalRow);
        controls::ContentDialog dialog; dialog.XamlRoot(window_.Content().as<xaml::FrameworkElement>().XamlRoot()); dialog.Title(winrt::box_value(L"Window ayarları"));
        dialog.Content(panel); dialog.PrimaryButtonText(L"Uygula"); dialog.CloseButtonText(L"İptal"); dialog.DefaultButton(controls::ContentDialogButton::Primary);
        try {
            if (co_await dialog.ShowAsync() == controls::ContentDialogResult::Primary) {
                options_.hidden = hidden.IsChecked().GetBoolean(); options_.zeroSize = zero.IsChecked().GetBoolean();
                options_.noTitle = noTitle.IsChecked().GetBoolean(); options_.owned = owned.IsChecked().GetBoolean(); options_.tool = tool.IsChecked().GetBoolean();
                const int ix = interval.SelectedIndex(); options_.refreshSeconds = ix == 0 ? 1 : ix == 2 ? 3 : ix == 3 ? 5 : ix == 4 ? 10 : 2;
                timer_.Stop(); timer_.Interval(std::chrono::seconds(options_.refreshSeconds)); timer_.Start();
                save_options(options_);
                Diagnostics::instance().write(L"INFO", L"Window list options updated."); refresh(true);
            }
        } catch (winrt::hresult_error const& e) { Diagnostics::instance().write(L"WARN", L"Options dialog: " + std::wstring(e.message().c_str())); }
    }

    winrt::fire_and_forget export_csv() {
        try {
            auto picker = winrt::Windows::Storage::Pickers::FileSavePicker();
            auto hwnd = reinterpret_cast<HWND>(window_.AppWindow().Id().Value);
            picker.as<::IInitializeWithWindow>()->Initialize(hwnd);
            picker.SuggestedFileName(L"OWinLister-windows");
            auto extensions = winrt::single_threaded_vector<winrt::hstring>(); extensions.Append(L".csv");
            picker.FileTypeChoices().Insert(L"CSV file", extensions);
            auto file = co_await picker.PickSaveFileAsync();
            if (!file) co_return;
            std::wofstream out(file.Path().c_str(), std::ios::trunc);
            if (!out) { Diagnostics::instance().write(L"ERROR", L"Could not open CSV export destination."); co_return; }
            out << L"Title,Process,Image path,PID,TID,HWND,State,Left,Top,Width,Height,Visible,Enabled,Owned,Tool window,Style,Extended style\r\n";
            for (auto const& r : displayed_) {
                out << csv_quote(r.title) << L',' << csv_quote(file_name(r.path)) << L',' << csv_quote(r.path) << L',' << r.pid << L',' << r.tid << L','
                    << csv_quote(hex_value(reinterpret_cast<std::uintptr_t>(r.hwnd))) << L',' << csv_quote(window_state(r)) << L',' << r.rect.left << L',' << r.rect.top << L','
                    << (r.rect.right-r.rect.left) << L',' << (r.rect.bottom-r.rect.top) << L',' << (r.visible?L"true":L"false") << L',' << (r.enabled?L"true":L"false") << L','
                    << (r.owned?L"true":L"false") << L',' << (r.tool?L"true":L"false") << L',' << csv_quote(hex_value(static_cast<std::uintptr_t>(r.style))) << L','
                    << csv_quote(hex_value(static_cast<std::uintptr_t>(r.exStyle))) << L"\r\n";
            }
            statusBlock_.Text(std::to_wstring(displayed_.size()) + L" pencere CSV olarak dışa aktarıldı.");
            Diagnostics::instance().write(L"INFO", L"CSV export completed.");
        } catch (winrt::hresult_error const& e) { Diagnostics::instance().write(L"WARN", L"CSV export failed: " + std::wstring(e.message().c_str())); }
        catch (...) { Diagnostics::instance().write(L"ERROR", L"CSV export failed unexpectedly."); }
    }

    xaml::Window window_{nullptr};
    xaml::DispatcherTimer timer_{nullptr};
    xaml::DispatcherTimer fadeTimer_{nullptr};
    controls::TextBlock titleBlock_{nullptr}, statusBlock_{nullptr};
    controls::Button closeButton_{nullptr};
    controls::TextBox search_{nullptr}; controls::ComboBox filter_{nullptr}, sort_{nullptr};
    controls::ScrollViewer listScroll_{nullptr}; controls::StackPanel listPanel_{nullptr}; HWND selectedHwnd_{};
    std::unordered_set<HWND> selectedWindows_;
    std::vector<WindowRecord> rows_, displayed_;
    std::vector<SearchTerm> searchTerms_;
    std::unordered_map<DWORD, std::wstring> pathCache_;
    std::unordered_map<HWND, std::chrono::steady_clock::time_point> firstSeen_;
    std::vector<WindowRecord> recentEvents_;
    Options options_{};
    std::atomic_bool refreshing_{};
    std::thread scanWorker_;
};
}
#include <fstream>
#include <shellapi.h>
#include <urlmon.h>
#pragma comment(lib, "urlmon.lib")

bool InstallWindowsAppRuntime() {
    wchar_t tempPath[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempPath);
    std::wstring installerPath = std::wstring(tempPath) + L"WindowsAppRuntimeInstall-x64.exe";

    DeleteFileW(installerPath.c_str());

    std::wstring url = std::wstring(L"https://") + L"aka.ms/windowsappsdk/1.8/latest/windowsappruntimeinstall-x64.exe";
    const HRESULT dl = URLDownloadToFileW(nullptr, url.c_str(), installerPath.c_str(), 0, nullptr);
    if (FAILED(dl)) {
        return false;
    }

    std::ifstream file(installerPath, std::ios::binary);
    char magic[2]{};
    file.read(magic, 2);
    file.close();
    if (magic[0] != 'M' || magic[1] != 'Z') {
        DeleteFileW(installerPath.c_str());
        return false;
    }

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = installerPath.c_str();
    sei.lpParameters = L"--quiet";
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei) || !sei.hProcess) {
        DeleteFileW(installerPath.c_str());
        return false;
    }

    WaitForSingleObject(sei.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(sei.hProcess, &exitCode);
    CloseHandle(sei.hProcess);
    DeleteFileW(installerPath.c_str());

    return (exitCode == 0 || exitCode == 3010);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR lpCmdLine, int) {
    bool bootstrapped = false;
    try {
        wchar_t executable[MAX_PATH]{};
        GetModuleFileNameW(nullptr, executable, MAX_PATH);
#ifdef OWINLISTER_ARCH_ARM64
        constexpr wchar_t runtimeArch[] = L"arm64";
#else
        constexpr wchar_t runtimeArch[] = L"x64";
#endif
        const auto runtimeDirectory = std::filesystem::path(executable).parent_path() / L"runtimes" / runtimeArch;
        SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS | LOAD_LIBRARY_SEARCH_USER_DIRS);
        const auto runtimeCookie = AddDllDirectory(runtimeDirectory.c_str());
        if (!runtimeCookie) throw winrt::hresult_error(HRESULT_FROM_WIN32(GetLastError()), L"Could not register the local runtimes directory.");
        const auto bootstrapPath = runtimeDirectory / L"Microsoft.WindowsAppRuntime.Bootstrap.dll";
        bootstrapModule = LoadLibraryExW(bootstrapPath.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!bootstrapModule) throw winrt::hresult_error(HRESULT_FROM_WIN32(GetLastError()), L"Could not load Windows App SDK bootstrap from runtimes/x64.");
        auto bootstrapInitialize = reinterpret_cast<BootstrapInitialize>(GetProcAddress(bootstrapModule, "MddBootstrapInitialize2"));
        bootstrapShutdown = reinterpret_cast<BootstrapShutdown>(GetProcAddress(bootstrapModule, "MddBootstrapShutdown"));
        if (!bootstrapInitialize || !bootstrapShutdown) throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND), L"Windows App SDK bootstrap entry points are missing.");
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        PACKAGE_VERSION minimum{};
        minimum.Version = WINDOWSAPPSDK_RUNTIME_VERSION_UINT64;
        const HRESULT boot = bootstrapInitialize(kSdkVersion, L"", minimum, kBootstrapPackagedNoop);

        if (FAILED(boot)) {
            if (lpCmdLine && std::wstring(lpCmdLine).find(L"--after-install") != std::wstring::npos) {
                const auto errMsg = L"Kurulum tamamlandı ancak Windows App SDK 1.8 yine de başlatılamadı.\n\nHata Kodu: " + std::to_wstring(static_cast<unsigned long>(boot));
                MessageBoxW(nullptr, errMsg.c_str(), L"OWinLister - Başlatma Hatası", MB_ICONERROR);
                return static_cast<int>(boot);
            }

            const int choice = MessageBoxW(
                nullptr,
                L"Bu uygulamanın çalışması için Windows App SDK 1.8 Runtime gereklidir.\n\nMicrosoft'tan otomatik indirilip kurulsun mu?",
                L"OWinLister - Eksik Library",
                MB_YESNO | MB_ICONQUESTION
            );

            if (choice == IDYES) {
                if (InstallWindowsAppRuntime()) {
                    wchar_t exePath[MAX_PATH]{};
                    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
                    ShellExecuteW(nullptr, L"open", exePath, L"--after-install", nullptr, SW_SHOWNORMAL);
                }
                else {
                    MessageBoxW(nullptr, L"Windows App SDK 1.8 kurulumu başarısız oldu. İnternet bağlantınızı kontrol edin veya paketi manuel kurun.", L"OWinLister - Kurulum Hatası", MB_ICONERROR);
                }
            }
            return static_cast<int>(boot);
        }

        bootstrapped = true;
        xaml::Application::Start([](auto&&) {
            auto app = winrt::make<App>();
            app.UnhandledException([](auto&&, xaml::UnhandledExceptionEventArgs const& e) {
                const auto code = static_cast<std::uint32_t>(e.Exception().value);
                Diagnostics::instance().write(L"FATAL", L"Unhandled WinUI exception 0x" + hex_value(code) + L": " + std::wstring(e.Message().c_str()));
#ifdef OWINLISTER_DEBUG
                e.Handled(true);
#endif
                });
            });
        bootstrapShutdown();
        bootstrapped = false;
        FreeLibrary(bootstrapModule); bootstrapModule = nullptr;
        return 0;
    }
    catch (winrt::hresult_error const& e) {
        Diagnostics::instance().write(L"FATAL", L"WinRT startup failure: " + std::wstring(e.message().c_str()));
        MessageBoxW(nullptr, e.message().c_str(), L"OWinLister startup error", MB_ICONERROR);
        if (bootstrapped && bootstrapShutdown) bootstrapShutdown();
        if (bootstrapModule) { FreeLibrary(bootstrapModule); bootstrapModule = nullptr; }
        return static_cast<int>(e.code());
    }
    catch (...) {
        Diagnostics::instance().write(L"FATAL", L"Unexpected startup failure.");
        MessageBoxW(nullptr, L"OWinLister encountered an unexpected startup error. See the diagnostics log.", L"OWinLister startup error", MB_ICONERROR);
        if (bootstrapped && bootstrapShutdown) bootstrapShutdown();
        if (bootstrapModule) { FreeLibrary(bootstrapModule); bootstrapModule = nullptr; }
        return 1;
    }
}
//int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
//    bool bootstrapped = false;
//    try {
//        winrt::init_apartment(winrt::apartment_type::single_threaded);
//        PACKAGE_VERSION minimum{};
//        minimum.Version = WINDOWSAPPSDK_RUNTIME_VERSION_UINT64;
//        const HRESULT boot = MddBootstrapInitialize2(kSdkVersion, L"", minimum, kBootstrapPackagedNoop);
//        if (FAILED(boot)) {
//            const auto message = L"Windows App SDK could not be initialized. Install the Windows App SDK 1.8 Runtime and try again.\n\nError: " + std::to_wstring(static_cast<unsigned long>(boot));
//            MessageBoxW(nullptr, message.c_str(), L"OWinLister startup error", MB_ICONERROR);
//            return static_cast<int>(boot);
//        }
//        bootstrapped = true;
//        xaml::Application::Start([](auto&&) {
//            auto app = winrt::make<App>();
//            app.UnhandledException([](auto&&, xaml::UnhandledExceptionEventArgs const& e) {
//                const auto code = static_cast<std::uint32_t>(e.Exception().value);
//                Diagnostics::instance().write(L"FATAL", L"Unhandled WinUI exception 0x" + hex_value(code) + L": " + std::wstring(e.Message().c_str()));
//#ifdef OWINLISTER_DEBUG
//                e.Handled(true);
//#endif
//            });
//        });
//        MddBootstrapShutdown();
//        bootstrapped = false;
//        return 0;
//    } catch (winrt::hresult_error const& e) {
//        Diagnostics::instance().write(L"FATAL", L"WinRT startup failure: " + std::wstring(e.message().c_str()));
//        MessageBoxW(nullptr, e.message().c_str(), L"OWinLister startup error", MB_ICONERROR);
//        if (bootstrapped) MddBootstrapShutdown();
//        return static_cast<int>(e.code());
//    } catch (...) {
//        Diagnostics::instance().write(L"FATAL", L"Unexpected startup failure.");
//        MessageBoxW(nullptr, L"OWinLister encountered an unexpected startup error. See the diagnostics log.", L"OWinLister startup error", MB_ICONERROR);
//        if (bootstrapped) MddBootstrapShutdown();
//        return 1;
//    }
//}

#ifdef OWINLISTER_DEBUG
int main() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    return wWinMain(GetModuleHandleW(nullptr), nullptr, GetCommandLineW(), SW_SHOWDEFAULT);
}
#endif
//Compressed source