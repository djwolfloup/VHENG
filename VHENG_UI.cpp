#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <filesystem>
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <array>
#include "VHENG_Spatial.hpp"
#include <numeric>
#include <algorithm>
#include <vector>
#include <limits>
#include <nlohmann/json.hpp>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <atomic>

namespace vheng::ui {
// Launcher menu definitions; no source or encoded-header responsibility.
enum class InputQuery {
    VideoInputFolder, IncludeSubfolders, VideoOutputFolder,
    RawSettings, StartCompression, Exit
};

struct InputQueryDefinition {
    InputQuery query;
    const char* text;
};

inline constexpr std::array<InputQueryDefinition, 6> input_queries{{
    {InputQuery::VideoInputFolder, "Video Input Folder"},
    {InputQuery::IncludeSubfolders, "Include Sub Folders"},
    {InputQuery::VideoOutputFolder, "Video Output Folder"},
    {InputQuery::RawSettings, "Raw YUV parameters"},
    {InputQuery::StartCompression, "Start Compress Video"},
    {InputQuery::Exit, "Exit"}
}};


namespace fs = std::filesystem;

std::atomic<bool> cancellation_requested{false};
BOOL WINAPI handle_cancel(DWORD event) {
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
    cancellation_requested.store(true);
    return TRUE;
}
struct CompressionCancellation {
    CompressionCancellation() {
        cancellation_requested.store(false);
        if (!SetConsoleCtrlHandler(handle_cancel, TRUE))
            throw std::runtime_error("Cannot prepare compression cancellation.");
    }
    ~CompressionCancellation() { SetConsoleCtrlHandler(handle_cancel, FALSE); }
};
void compression_checkpoint() {
    if (cancellation_requested.load()) throw std::runtime_error("Compression cancelled.");
}

std::wstring wide(const std::string& text) {
    if (text.empty()) return {};
    const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                        text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (!size) throw std::runtime_error("Invalid UTF-8 text.");
    std::wstring result(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                        static_cast<int>(text.size()), result.data(), size);
    return result;
}

std::string utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const auto size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
        text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (!size) throw std::runtime_error("Invalid Unicode text.");
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
        static_cast<int>(text.size()), result.data(), size, nullptr, nullptr);
    return result;
}

struct Preferences {
    fs::path input_folder;
    bool include_subfolders = false;
    fs::path output_folder;
    std::string raw_parameters;
};

fs::path settings_path() {
    PWSTR folder = nullptr;
    const auto status = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder);
    if (FAILED(status)) throw std::runtime_error("Cannot locate your LocalAppData folder.");
    const fs::path result = fs::path(folder) / L"VHENG" / L"settings.json";
    CoTaskMemFree(folder);
    return result;
}

Preferences load_preferences(const fs::path& path) {
    if (!fs::exists(path)) return {};
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open saved settings.");
    const auto json = nlohmann::json::parse(input);
    Preferences result;
    result.input_folder = wide(json.value("input_folder", std::string{}));
    result.output_folder = wide(json.value("output_folder", std::string{}));
    result.include_subfolders = json.value("include_subfolders", false);
    result.raw_parameters=json.value("raw_parameters",std::string{});
    return result;
}

void save_preferences(const fs::path& path, const Preferences& prefs) {
    fs::create_directories(path.parent_path());
    const auto temporary = fs::path(path.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp");
    const nlohmann::json json{
        {"input_folder", utf8(prefs.input_folder.wstring())},
        {"include_subfolders", prefs.include_subfolders},
        {"output_folder", utf8(prefs.output_folder.wstring())},
        {"raw_parameters",prefs.raw_parameters}
    };
    try {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output << json.dump(2) << '\n';
        output.close();
        if (!output) throw std::runtime_error("Cannot write saved settings.");
        if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot replace saved settings.");
    } catch (...) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw;
    }
}

// These are file selections, not prepared source headers or histogram rows.
struct FileScanEntry {
    fs::path input_file,relative_path,output_file;
    bool destination_exists,duplicate_destination=false;
};

int compare_paths(const fs::path& left, const fs::path& right) {
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) - CSTR_EQUAL;
}

std::vector<FileScanEntry> scan_files(const Preferences& prefs) {
    if (prefs.input_folder.empty() || !fs::is_directory(prefs.input_folder))
        throw std::runtime_error("Select an existing video input folder first.");
    if (prefs.output_folder.empty() || !fs::is_directory(prefs.output_folder))
        throw std::runtime_error("Select an existing video output folder first.");
    const auto root = fs::absolute(prefs.input_folder).lexically_normal();
    const auto destination = fs::absolute(prefs.output_folder).lexically_normal();
    std::vector<FileScanEntry> files;

    const auto collect = [&](const fs::directory_entry& entry) {
        if (!entry.is_regular_file()) return;
        auto ext=entry.path().extension().wstring();
        if(_wcsicmp(ext.c_str(),L".mp4") && _wcsicmp(ext.c_str(),L".yuv") && _wcsicmp(ext.c_str(),L".mkv"))return;
        auto relative=entry.path().lexically_relative(root);
        auto output=destination/relative;
        output.replace_extension(L".vheng");
        FileScanEntry item{entry.path(),relative,output,fs::exists(output)};
        files.push_back(std::move(item));
    };
    if (prefs.include_subfolders) {
        for (fs::recursive_directory_iterator it(root), end; it != end; ++it) {
            // Do not follow junctions/directory links into cycles or other trees.
            const auto attributes = GetFileAttributesW(it->path().c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT)
                && it->is_directory()) {
                it.disable_recursion_pending();
                continue;
            }
            collect(*it);
        }
    } else {
        for (const auto& entry : fs::directory_iterator(root)) collect(entry);
    }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        const auto order = compare_paths(a.relative_path, b.relative_path);
        return order != 0 ? order < 0 : a.relative_path.native() < b.relative_path.native();
    });
    // A case-sensitive source directory can contain names that collide on output.
    std::vector<std::size_t> destinations(files.size());
    std::iota(destinations.begin(), destinations.end(), std::size_t{0});
    std::sort(destinations.begin(), destinations.end(), [&](auto a, auto b) {
        return compare_paths(files[a].output_file, files[b].output_file) < 0;
    });
    for (std::size_t i = 1; i < destinations.size(); ++i) {
        auto& a = files[destinations[i - 1]];
        auto& b = files[destinations[i]];
        if (compare_paths(a.output_file, b.output_file) == 0)
            a.duplicate_destination = b.duplicate_destination = true;
    }
    return files;
}

template<class T> struct ComObject {
    T* value = nullptr;
    ~ComObject() { if (value) value->Release(); }
    ComObject() = default;
    ComObject(const ComObject&) = delete;
    ComObject& operator=(const ComObject&) = delete;
    T* operator->() const { return value; }
};

std::optional<fs::path> choose_folder(const fs::path& previous, bool input, HWND owner) {
    ComObject<IFileOpenDialog> dialog;
    auto status = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog.value));
    if (FAILED(status)) throw std::runtime_error("Cannot open the Windows folder picker.");
    const auto check = [](HRESULT result) {
        if (FAILED(result)) throw std::runtime_error("The Windows folder picker could not complete the selection.");
    };
    // Independent histories for input and output; these do not encode codec data.
    static constexpr GUID input_history{0x67341c0a,0x9bd4,0x4e1d,{0x89,0x5b,0x72,0x4d,0x7d,0x5d,0xba,0x01}};
    static constexpr GUID output_history{0x67341c0a,0x9bd4,0x4e1d,{0x89,0x5b,0x72,0x4d,0x7d,0x5d,0xba,0x02}};
    check(dialog->SetClientGuid(input ? input_history : output_history));
    FILEOPENDIALOGOPTIONS options{};
    check(dialog->GetOptions(&options));
    check(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR));
    check(dialog->SetTitle(input ? L"VHENG - Select Video Input Folder" : L"VHENG - Select Video Output Folder"));
    check(dialog->SetOkButtonLabel(L"Select Folder"));
    if (!previous.empty()) {
        ComObject<IShellItem> folder;
        if (SUCCEEDED(SHCreateItemFromParsingName(previous.c_str(), nullptr, IID_PPV_ARGS(&folder.value))))
            check(dialog->SetFolder(folder.value));
    }
    status = dialog->Show(owner);
    if (status == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    check(status);
    ComObject<IShellItem> selected;
    check(dialog->GetResult(&selected.value));
    PWSTR name = nullptr;
    check(selected->GetDisplayName(SIGDN_FILESYSPATH, &name));
    const fs::path result(name);
    CoTaskMemFree(name);
    return result;
}

class Console {
    HANDLE output_ = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE input_ = GetStdHandle(STD_INPUT_HANDLE);
    DWORD original_mode_{};
    WORD original_attributes_ = 7;
    bool terminal_ = false;
    bool virtual_terminal_ = false;
public:
    Console() {
        terminal_ = GetConsoleMode(output_, &original_mode_) != 0;
        if (terminal_) {
            CONSOLE_SCREEN_BUFFER_INFO info{};
            if (GetConsoleScreenBufferInfo(output_, &info)) original_attributes_ = info.wAttributes;
            virtual_terminal_ = SetConsoleMode(output_, original_mode_ | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
            SetConsoleTitleW(L"VHENG - Video Compression");
        }
    }
    ~Console() {
        if (terminal_) {
            if (virtual_terminal_) print(L"\x1b[0m");
            SetConsoleTextAttribute(output_, original_attributes_);
            SetConsoleMode(output_, original_mode_);
        }
    }
    void print(const std::wstring& text) const {
        if (terminal_) {
            std::size_t offset = 0;
            while (offset < text.size()) {
                DWORD written{};
                const auto amount = static_cast<DWORD>(std::min<std::size_t>(text.size() - offset, 16000));
                if (!WriteConsoleW(output_, text.data() + offset, amount, &written, nullptr) || !written) break;
                offset += written;
            }
        } else {
            std::cout << utf8(text) << std::flush;
        }
    }
    void screen(const std::wstring& title) const {
        if (terminal_) {
            if (virtual_terminal_) print(L"\x1b[37;40m\x1b[2J\x1b[H");
            else {
                CONSOLE_SCREEN_BUFFER_INFO info{};
                if (GetConsoleScreenBufferInfo(output_, &info)) {
                    DWORD written{};
                    const DWORD cells = static_cast<DWORD>(info.dwSize.X) * info.dwSize.Y;
                    FillConsoleOutputCharacterW(output_, L' ', cells, {0,0}, &written);
                    FillConsoleOutputAttribute(output_, 7, cells, {0,0}, &written);
                    SetConsoleCursorPosition(output_, {0,0});
                    SetConsoleTextAttribute(output_, 7);
                }
            }
        }
        print(std::wstring(70, L'═') + L"\n" + title + L"\n" + std::wstring(70, L'═') + L"\n\n");
    }
    std::optional<std::wstring> line(const std::wstring& prompt) const {
        print(prompt);
        DWORD mode{};
        std::wstring text;
        if (GetConsoleMode(input_, &mode)) {
            wchar_t buffer[256];
            do {
                DWORD read{};
                if (!ReadConsoleW(input_, buffer, 256, &read, nullptr) || !read) return std::nullopt;
                text.append(buffer, read);
            } while (text.find(L'\n') == std::wstring::npos);
            if (text.find(wchar_t{26}) != std::wstring::npos) return std::nullopt;
        } else {
            std::string raw;
            if (!std::getline(std::cin, raw)) return std::nullopt;
            text = wide(raw);
        }
        const auto first = text.find_first_not_of(L" \t\r\n");
        if (first == std::wstring::npos) return std::wstring{};
        return text.substr(first, text.find_last_not_of(L" \t\r\n") - first + 1);
    }
    bool pause() const { return line(L"\nPress Enter to return to the menu...").has_value(); }
    std::pair<std::size_t, std::size_t> dimensions() const {
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (terminal_ && GetConsoleScreenBufferInfo(output_, &info))
            return {static_cast<std::size_t>(info.srWindow.Right - info.srWindow.Left + 1),
                    static_cast<std::size_t>(info.srWindow.Bottom - info.srWindow.Top + 1)};
        return {80, 30};
    }
};

std::wstring shown_path(const fs::path& path) {
    return path.empty() ? L"Not selected" : path.wstring();
}

void main_screen(const Console& console, const Preferences& prefs, const std::wstring& notice) {
    console.screen(L"VHENG — Video Compression");
    for (std::size_t i = 0; i < input_queries.size(); ++i) {
        const auto& query = input_queries[i];
        std::wstring value;
        switch (query.query) {
            case InputQuery::VideoInputFolder: value = shown_path(prefs.input_folder); break;
            case InputQuery::IncludeSubfolders: value = prefs.include_subfolders ? L"Yes" : L"No"; break;
            case InputQuery::VideoOutputFolder: value = shown_path(prefs.output_folder); break;
            case InputQuery::RawSettings: value = wide(prefs.raw_parameters); break;
            default: break;
        }
        std::wostringstream row;
        row << (i + 1) << L": " << std::left << std::setw(20) << wide(query.text);
        if (!value.empty()) row << L": \"" << value << L"\"";
        console.print(row.str() + L"\n");
    }
    console.print(L"\n" + std::wstring(70, L'─') + L"\n");
    if (!notice.empty()) console.print(notice + L"\n\n");
}

vheng50::RawInput raw_parameters(const std::wstring& input){
    std::wistringstream fields(input);
    std::wstring size,format,rate,extra;
    if(!(fields>>size>>format>>rate) || (fields>>extra))
        throw std::runtime_error("Enter WIDTHxHEIGHT PIXEL_FORMAT FRAME_RATE, for example 1920x1080 yuv420p 30.");
    const auto x=size.find_first_of(L"xX");
    if(x==size.npos)throw std::runtime_error("Expected WIDTHxHEIGHT");
    auto dimension=[](const std::wstring& text){
        if(text.empty() || text.find_first_not_of(L"0123456789")!=text.npos)throw std::runtime_error("Invalid raw dimension");
        const auto n=std::stoul(text);
        if(n==0||n>65535)throw std::runtime_error("Invalid raw dimension");
        return int(n);
    };
    return {dimension(size.substr(0,x)),dimension(size.substr(x+1)),utf8(format),utf8(rate)};
}
bool choose_raw(const Console& console,Preferences& prefs){
    auto line=console.line(L"Raw YUV width x height, pixel format and frame rate (example: 1920x1080 yuv420p 30): ");
    if(!line||line->empty())return false;
    raw_parameters(*line);prefs.raw_parameters=utf8(*line);return true;
}
vheng50::RawInput folder_parameters(const fs::path& input, const std::string& fallback) {
    if (_wcsicmp(input.extension().c_str(), L".yuv")) return {};
    const auto manifest = input.parent_path() / L"vheng-yuv.json";
    if (fs::exists(manifest)) {
        std::ifstream stream(manifest, std::ios::binary);
        if (!stream) throw std::runtime_error("Cannot open vheng-yuv.json");
        const auto entries = nlohmann::json::parse(stream);
        if (!entries.is_object()) throw std::runtime_error("Expected a filename map in vheng-yuv.json");
        for (const auto& [name, settings] : entries.items()) {
            if (!_wcsicmp(wide(name).c_str(), input.filename().c_str()))
                return raw_parameters(wide(settings.get<std::string>()));
        }
    }
    if (!fallback.empty()) return raw_parameters(wide(fallback));
    throw std::runtime_error("Missing raw layout. Set the batch raw parameters or add the filename to vheng-yuv.json.");
}
bool review_files(const Console& console,const Preferences& prefs){
    auto files=scan_files(prefs);
    if(files.empty()){console.print(L"No MP4, MKV or YUV files found.\n");return console.pause();}
    bool blocked=false;
    for(const auto& f:files){
        console.print(f.relative_path.wstring()+L" -> "+f.output_file.wstring()+
            (f.destination_exists?L" [already exists]":f.duplicate_destination?L" [duplicate destination]":L"")+L"\n");
        blocked|=f.destination_exists||f.duplicate_destination;
    }
    if(blocked){console.print(L"Resolve the output conflicts before encoding.\n");return console.pause();}
    const auto ok=console.line(L"1: Compress these files    2: Back\n");
    if(!ok)return false;
    if(*ok!=L"1")return true;
    CompressionCancellation cancel;
    for(const auto& f:files){
        try{
            compression_checkpoint();
            auto raw=folder_parameters(f.input_file,prefs.raw_parameters);
            console.print(L"Encoding "+f.relative_path.wstring()+L"\n");
            auto r=vheng50::compress(f.input_file,f.output_file,raw,[&](uint64_t n){
                compression_checkpoint();if(n && !(n%12))console.print(std::to_wstring(n)+L" frames encoded\n");
            });
            console.print(L"Saved "+std::to_wstring(r.frames)+L" frames, "+std::to_wstring(r.bytes)+L" bytes.\n");
        }catch(const std::exception& e){console.print(f.relative_path.wstring()+L": "+wide(e.what())+L"\n");if(cancellation_requested)break;}
    }
    return console.pause();
}
int run(const fs::path& preferences_file) {
    Console console;
    Preferences prefs;
    std::wstring notice;
    try { prefs = load_preferences(preferences_file); }
    catch (const std::exception&) { notice = L"Saved settings could not be read. Starting with default selections."; }
    for (;;) {
        main_screen(console, prefs, notice);
        const auto answer = console.line(L"Select option (1-6): ");
        if (!answer || *answer == L"6") return 0;
        notice.clear();
        try {
            bool changed = false;
            if (*answer == L"1" || *answer == L"3") {
                const bool input = *answer == L"1";
                auto& folder = input ? prefs.input_folder : prefs.output_folder;
                const auto picked = choose_folder(folder, input, GetConsoleWindow());
                if (picked) { folder = *picked; changed = true; }
            } else if (*answer == L"2") {
                prefs.include_subfolders = !prefs.include_subfolders;
                changed = true;
            } else if (*answer == L"4") {
                changed = choose_raw(console, prefs);
            } else if (*answer == L"5") {
                if (!review_files(console, prefs)) return 0;
            } else {
                notice = L"Please select a number from 1 to 6.";
            }
            if (changed) {
                try { save_preferences(preferences_file, prefs); }
                catch (const std::exception&) {
                    notice = L"Selection changed for this session, but settings could not be saved.";
                }
            }
        } catch (const fs::filesystem_error& error) {
            notice = L"File scan could not complete. Check access to: " + error.path1().wstring();
        } catch (const std::exception& error) {
            notice = wide(error.what());
        }
    }
}
} // namespace vheng::ui

int wmain(int argc,wchar_t** argv){
    const auto com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
    if(FAILED(com))return 1;
    int status=1;
    try{
        using namespace vheng::ui;
        if(argc==1)status=run(settings_path());
        else{
            const std::wstring cmd=argv[1];
            if((cmd==L"--compress" && (argc==4||argc==7)) || (cmd==L"--decompress" && argc==4)){
                CompressionCancellation cancel;
                auto progress=[](uint64_t n){compression_checkpoint();if(n && !(n%12))std::wcout<<n<<L" frames processed\n";};
                vheng50::Result result;
                if(cmd==L"--decompress")result=vheng50::decompress(argv[2],argv[3],progress);
                else{
                    vheng50::RawInput raw;
                    if(argc==7)raw=raw_parameters(std::wstring(argv[4])+L" "+argv[5]+L" "+argv[6]);
                    if(argc==4)raw=folder_parameters(argv[2],{});
                    result=vheng50::compress(argv[2],argv[3],raw,progress);
                }
                std::wcout<<result.frames<<L" frames, "<<result.groups<<L" groups, "<<result.bytes<<L" bytes\n";status=0;
            }else{
                std::wcerr<<L"VHENG Format 50 RC4\n  --compress input.mp4 output.vheng\n"
                    L"  --compress input.yuv output.vheng WIDTHxHEIGHT PIXEL_FORMAT FRAME_RATE\n"
                    L"  --decompress input.vheng output.yuv\n";
                status=cmd==L"--help"?0:1;
            }
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';}
    CoUninitialize();return status;
}


