#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <filesystem>
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <map>
#include "VHENG_Spatial.hpp"
extern "C" {
#include <libavutil/log.h>
}
#include <chrono>
#include <numeric>
#include <algorithm>
#include <vector>
#include <nlohmann/json.hpp>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string_view>
#include <stdexcept>
#include <atomic>

namespace vheng::ui {
namespace fs = std::filesystem;
constexpr wchar_t release_name[] = L"VHENG Format 80 RC8";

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

std::wstring wide(const std::string& text) {
    if (text.empty()) return {};
    const auto size =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (!size) throw std::runtime_error("Invalid UTF-8 text.");
    std::wstring result(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(),
                        size);
    return result;
}

std::string utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const auto size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()),
                                          nullptr, 0, nullptr, nullptr);
    if (!size) throw std::runtime_error("Invalid Unicode text.");
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(),
                        size, nullptr, nullptr);
    return result;
}

// Saved preferences and input discovery
struct Preferences {
    fs::path input_folder;
    bool include_subfolders = false;
    fs::path output_folder;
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
    return result;
}

void save_preferences(const fs::path& path, const Preferences& prefs) {
    fs::create_directories(path.parent_path());
    const auto temporary = fs::path(path.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp");
    const nlohmann::json json{{"input_folder", utf8(prefs.input_folder.wstring())},
                              {"include_subfolders", prefs.include_subfolders},
                              {"output_folder", utf8(prefs.output_folder.wstring())}};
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

struct FileScanEntry {
    fs::path relative_path, output_file;
    bool raw, destination_exists, duplicate_destination = false;
};

int compare_paths(const fs::path& left, const fs::path& right) {
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) - CSTR_EQUAL;
}

// Discovery only. The demuxer probes file contents when a file is opened.
constexpr const wchar_t* video_extensions[] = {
    L".mp4",  L".m4v",  L".mov", L".qt",    L".mkv",  L".webm",  L".avi",   L".mxf",  L".nut", L".mj2",  L".ts",
    L".m2ts", L".mts",  L".m2t", L".mpg",   L".mpeg", L".m1v",   L".m2v",   L".mpv",  L".vob", L".vro",  L".wmv",
    L".asf",  L".flv",  L".f4v", L".3gp",   L".3gpp", L".3g2",   L".ogv",   L".divx", L".rm",  L".rmvb", L".dv",
    L".dif",  L".y4m",  L".ivf", L".mjpeg", L".mjpg", L".h263",  L".h264",  L".264",  L".avc", L".h265", L".265",
    L".hevc", L".h266", L".vvc", L".av1",   L".obu",  L".dnxhd", L".dnxhr", L".gif",  L".apng"};
constexpr const wchar_t* raw_extensions[] = {L".yuv",  L".raw",  L".rgb",    L".bgr",  L".rgba",
                                             L".bgra", L".gray", L".gray16", L".i420", L".yuy2",
                                             L".uyvy", L".nv12", L".nv21",   L".p010", L".p016"};
template <size_t N> bool listed(const std::wstring& ext, const wchar_t* const (&choices)[N]) {
    return std::any_of(std::begin(choices), std::end(choices), [&](auto e) { return !_wcsicmp(ext.c_str(), e); });
}
std::vector<FileScanEntry> scan_files(const Preferences& prefs, const fs::path& root) {
    if (prefs.input_folder.empty() || !fs::is_directory(prefs.input_folder))
        throw std::runtime_error("Select an existing video input folder first.");
    if (prefs.output_folder.empty() || !fs::is_directory(prefs.output_folder))
        throw std::runtime_error("Select an existing video output folder first.");
    const auto destination = fs::absolute(prefs.output_folder).lexically_normal();
    std::vector<FileScanEntry> files;

    const auto collect = [&](const fs::directory_entry& entry) {
        if (!entry.is_regular_file()) return;
        const auto ext = entry.path().extension().wstring();
        const bool raw = listed(ext, raw_extensions);
        if (!raw && !listed(ext, video_extensions)) return;
        auto relative = entry.path().lexically_relative(root);
        auto output = destination / relative;
        output.replace_extension(L".vheng");
        const bool exists = fs::exists(output);
        files.push_back({std::move(relative), std::move(output), raw, exists});
    };
    if (prefs.include_subfolders) {
        for (fs::recursive_directory_iterator it(root), end; it != end; ++it) {
            // Do not follow junctions/directory links into cycles or other trees.
            const auto attributes = GetFileAttributesW(it->path().c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
                it->is_directory()) {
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
    std::sort(destinations.begin(), destinations.end(),
              [&](auto a, auto b) { return compare_paths(files[a].output_file, files[b].output_file) < 0; });
    for (std::size_t i = 1; i < destinations.size(); ++i) {
        auto& a = files[destinations[i - 1]];
        auto& b = files[destinations[i]];
        if (compare_paths(a.output_file, b.output_file) == 0)
            a.duplicate_destination = b.duplicate_destination = true;
    }
    return files;
}

vheng70::RawInput parse_layout(const std::wstring& input) {
    std::wistringstream fields(input);
    std::wstring size, format, rate, extra;
    if (!(fields >> size >> format >> rate) || (fields >> extra))
        throw std::runtime_error(
            "Expected WIDTHxHEIGHT PIXEL_FORMAT FRAME_RATE, for example 1920x1080 yuv420p 30.");
    const auto x = size.find_first_of(L"xX");
    if (x == size.npos) throw std::runtime_error("Expected WIDTHxHEIGHT");
    auto dimension = [](const std::wstring& text) {
        if (text.empty() || text.find_first_not_of(L"0123456789") != text.npos)
            throw std::runtime_error("Invalid raw dimension");
        const auto n = std::stoul(text);
        if (n == 0 || n > 65535) throw std::runtime_error("Invalid raw dimension");
        return int(n);
    };
    return {dimension(size.substr(0, x)), dimension(size.substr(x + 1)), utf8(format), utf8(rate)};
}

// A batch retains only the current directory's raw layout map. Video
// inputs never open it. Validate a setting when its file is selected.
class RawLayouts {
    static constexpr auto missing = "Missing raw layout. Add this file to vheng-yuv.json.";
    struct Less {
        bool operator()(const std::wstring& a, const std::wstring& b) const {
            return _wcsicmp(a.c_str(), b.c_str()) < 0;
        }
    };
    fs::path loaded;
    std::map<std::wstring, nlohmann::json, Less> entries;

  public:
    vheng70::RawInput lookup(const fs::path& input) {
        const auto manifest = input.parent_path() / L"vheng-yuv.json";
        if (manifest != loaded) {
            std::ifstream stream(manifest, std::ios::binary);
            if (!stream) {
                if (!fs::exists(manifest)) throw std::runtime_error(missing);
                throw std::runtime_error("Cannot open vheng-yuv.json");
            }
            auto json = nlohmann::json::parse(stream);
            if (!json.is_object()) throw std::runtime_error("Expected a filename map in vheng-yuv.json");
            entries.clear();
            for (auto& [name, settings] : json.items()) entries.try_emplace(wide(name), std::move(settings));
            loaded = manifest;
        }
        auto pos = entries.find(input.filename().native());
        if (pos == entries.end()) throw std::runtime_error(missing);
        return parse_layout(wide(pos->second.get<std::string>()));
    }
};

// Folder selection and console display
template <class T> struct ComObject {
    T* value = nullptr;
    ~ComObject() {
        if (value) value->Release();
    }
    ComObject() = default;
    ComObject(const ComObject&) = delete;
    ComObject& operator=(const ComObject&) = delete;
    T* operator->() const { return value; }
};

std::optional<fs::path> choose_folder(const fs::path& previous, bool input, HWND owner) {
    ComObject<IFileOpenDialog> dialog;
    auto status =
        CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog.value));
    if (FAILED(status)) throw std::runtime_error("Cannot open the Windows folder picker.");
    const auto check = [](HRESULT result) {
        if (FAILED(result)) throw std::runtime_error("The Windows folder picker could not complete the selection.");
    };
    // Independent histories for input and output; these do not encode codec data.
    static constexpr GUID input_history{
        0x67341c0a, 0x9bd4, 0x4e1d, {0x89, 0x5b, 0x72, 0x4d, 0x7d, 0x5d, 0xba, 0x01}};
    static constexpr GUID output_history{
        0x67341c0a, 0x9bd4, 0x4e1d, {0x89, 0x5b, 0x72, 0x4d, 0x7d, 0x5d, 0xba, 0x02}};
    check(dialog->SetClientGuid(input ? input_history : output_history));
    FILEOPENDIALOGOPTIONS options{};
    check(dialog->GetOptions(&options));
    check(
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR));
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
            SetConsoleTitleW(release_name);
            if (virtual_terminal_)
                print(L"\x1b[37;40m\x1b[2J\x1b[H");
            else {
                CONSOLE_SCREEN_BUFFER_INFO info{};
                if (GetConsoleScreenBufferInfo(output_, &info)) {
                    DWORD written{};
                    const DWORD cells = static_cast<DWORD>(info.dwSize.X) * info.dwSize.Y;
                    FillConsoleOutputCharacterW(output_, L' ', cells, {0, 0}, &written);
                    FillConsoleOutputAttribute(output_, 7, cells, {0, 0}, &written);
                    SetConsoleCursorPosition(output_, {0, 0});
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
    bool interactive() const { return terminal_; }
    void status(const std::wstring& name, const std::wstring& fields, bool final) const {
        if (!terminal_) {
            if (final) print(name + L" | " + fields + L"\n");
            return;
        }
        // Leave the last column unused to prevent a wrap on every refresh.
        CONSOLE_SCREEN_BUFFER_INFO info{};
        const bool known = GetConsoleScreenBufferInfo(output_, &info) != 0;
        const std::size_t width = known ? info.srWindow.Right - info.srWindow.Left : 79;
        std::wstring line;
        if (width > fields.size() + 3) {
            auto room = width - fields.size() - 3;
            // Reserve two columns for wide characters. Keep the distinguishing end of a long path.
            if (std::any_of(name.begin(), name.end(), [](wchar_t c) { return c > 127; })) room /= 2;
            if (name.size() <= room)
                line = name;
            else if (room > 3) {
                auto start = name.size() - (room - 3);
                if (IS_LOW_SURROGATE(name[start])) ++start;
                line = L"..." + name.substr(start);
            }
            if (!line.empty()) line += L" | ";
        }
        line += fields;
        if (!final && line.size() > width) line.resize(width);
        if (!virtual_terminal_ && known) {
            DWORD written{};
            FillConsoleOutputCharacterW(output_, L' ', info.dwSize.X, {0, info.dwCursorPosition.Y}, &written);
        }
        print(L"\r" + line + (virtual_terminal_ ? L"\x1b[K" : L"") + (final ? L"\n" : L""));
    }
};

std::wstring shown_path(const fs::path& path) {
    return path.empty() ? L"Not selected" : path.wstring();
}

void main_screen(const Console& console, const Preferences& prefs, const std::wstring& notice) {
    console.screen(release_name);
    auto option = [&](unsigned n, const wchar_t* label, const std::wstring& value = {}) {
        std::wostringstream line;
        line << n << L": " << std::left << std::setw(20) << label;
        if (!value.empty()) line << L": \"" << value << L"\"";
        console.print(line.str() + L"\n");
    };
    option(1, L"Video Input Folder", shown_path(prefs.input_folder));
    option(2, L"Include Subfolders", prefs.include_subfolders ? L"Yes" : L"No");
    option(3, L"Video Output Folder", shown_path(prefs.output_folder));
    option(4, L"Start Compression");
    option(5, L"Exit");
    console.print(L"\n" + std::wstring(70, L'─') + L"\n");
    if (!notice.empty()) console.print(notice + L"\n\n");
}

// Progress and the final per-file report
std::wstring byte_count(uint64_t bytes) {
    auto digits = std::to_wstring(bytes);
    for (auto i = digits.size(); i > 3; i -= 3) digits.insert(i - 3, 1, L',');
    return digits + L" B";
}

using Clock = std::chrono::steady_clock;
class LiveLine final : public vheng70::FrameDisplay {
    const Console& console;
    const std::wstring& name;
    Clock::time_point start, next;

  public:
    LiveLine(const Console& c, const std::wstring& n, Clock::time_point t)
        : console(c), name(n), start(t), next(t) {}
    void refresh() override {
        const auto now = Clock::now();
        if (now < next) return;
        next = now + std::chrono::milliseconds(200);
        const auto frames = finished.load(std::memory_order_relaxed);
        std::wostringstream line;
        line << std::fixed << std::setprecision(3) << std::chrono::duration<double>(now - start).count() << L" s | "
             << frames << (frames == 1 ? L" frame" : L" frames");
        console.status(name, line.str(), false);
    }
};

#if VHENG_SENSORS
struct DiagnosticProgress final : vheng70::FrameDisplay {
    uint64_t reported = 0;
    void refresh() override {
        const auto done = finished.load(std::memory_order_relaxed);
        while (done - reported >= 12) {
            reported += 12;
            std::cerr << "[VHENG] " << reported << " frames processed\n";
        }
    }
};
#endif

// File processing and batch review
void process_file(const Console& console, const fs::path& input, const fs::path& output, const std::wstring& name,
                  bool restore, const vheng70::RawInput& raw) {
    const auto start = Clock::now();
    std::optional<LiveLine> live;
    vheng70::FrameDisplay* progress = nullptr;
    if (console.interactive()) progress = &live.emplace(console, name, start);
#if VHENG_SENSORS
    DiagnosticProgress diagnostic;
    if (!progress) progress = &diagnostic;
#endif
    try {
        const auto result = restore ? vheng70::decompress(input, output, cancellation_requested, progress)
                                    : vheng70::compress(input, output, raw, cancellation_requested, progress);
        const auto seconds = std::chrono::duration<double>(Clock::now() - start).count();
        std::wostringstream line;
        line << std::fixed << std::setprecision(3) << seconds << L" s | "
             << byte_count(restore ? result.native_bytes : result.archive_bytes) << L" | " << std::setprecision(2)
             << double(result.native_bytes) / result.archive_bytes << L":1 | " << result.frames
             << (result.frames == 1 ? L" frame" : L" frames");
        console.status(name, line.str(), true);
    } catch (...) {
        console.status({}, {}, false);
        throw;
    }
}

bool review_files(const Console& console, const Preferences& prefs) {
    const auto root = prefs.input_folder.empty() ? fs::path{} : fs::absolute(prefs.input_folder).lexically_normal();
    const auto files = scan_files(prefs, root);
    if (files.empty()) {
        console.print(L"No video files found.\n");
        return console.pause();
    }
    bool blocked = false;
    for (const auto& f : files) {
        if (!f.destination_exists && !f.duplicate_destination) continue;
        console.print(f.relative_path.wstring() + L" -> " + f.output_file.wstring() +
                      (f.destination_exists ? L" [already exists]\n" : L" [duplicate destination]\n"));
        blocked = true;
    }
    if (blocked) {
        console.print(L"Resolve the output conflicts before encoding.\n");
        return console.pause();
    }
    const auto scope =
        files.size() == 1 ? files.front().relative_path.wstring() : std::to_wstring(files.size()) + L" files";
    const auto ok = console.line(L"1: Compress " + scope + L"    2: Back\n");
    if (!ok) return false;
    if (*ok != L"1") return true;
    CompressionCancellation cancel;
    RawLayouts layouts;
    for (const auto& f : files) {
        if (cancellation_requested.load()) break;
        const auto& name = f.relative_path.native();
        try {
            const auto input = root / f.relative_path;
            const auto raw = f.raw ? layouts.lookup(input) : vheng70::RawInput{};
            process_file(console, input, f.output_file, name, false, raw);
        } catch (const std::exception& e) {
            console.print(name + L": " + wide(e.what()) + L"\n");
        }
    }
    return console.pause();
}

// Interactive and command-line entry points
int run(const fs::path& preferences_file) {
    Console console;
    Preferences prefs;
    std::wstring notice;
    try {
        prefs = load_preferences(preferences_file);
    } catch (const std::exception&) {
        notice = L"Saved settings could not be read. Starting with default selections.";
    }
    for (;;) {
        main_screen(console, prefs, notice);
        const auto answer = console.line(L"Select option (1-5): ");
        if (!answer || *answer == L"5") return 0;
        notice.clear();
        try {
            if (*answer == L"1" || *answer == L"3") {
                const bool input = *answer == L"1";
                auto& folder = input ? prefs.input_folder : prefs.output_folder;
                const auto picked = choose_folder(folder, input, GetConsoleWindow());
                if (!picked) continue;
                folder = *picked;
            } else if (*answer == L"2") {
                prefs.include_subfolders = !prefs.include_subfolders;
            } else if (*answer == L"4") {
                if (!review_files(console, prefs)) return 0;
                continue;
            } else {
                notice = L"Please select a number from 1 to 5.";
                continue;
            }
            try {
                save_preferences(preferences_file, prefs);
            } catch (const std::exception&) {
                notice = L"Selection changed for this session, but settings could not be saved.";
            }
        } catch (const fs::filesystem_error& error) {
            notice = L"File scan could not complete. Check access to: " + error.path1().wstring();
        } catch (const std::exception& error) {
            notice = wide(error.what());
        }
    }
}

int command_line(int argc, wchar_t** argv) {
    const std::wstring_view cmd = argv[1];
    if (cmd == L"--version" && argc == 2) {
        std::wcout << release_name << L'\n';
        return 0;
    }
    if (cmd == L"--info" && argc == 3) {
        std::cout << vheng70::archive_info(argv[2]);
        return 0;
    }
    if (cmd == L"--formats" && argc == 2) {
        std::cout << vheng70::pixel_formats();
        return 0;
    }
    const bool restore = cmd == L"--decompress" && argc == 4;
    if (restore || (cmd == L"--compress" && (argc == 4 || argc == 7))) {
        CompressionCancellation cancel;
        Console console;
        const fs::path input = argv[2];
        vheng70::RawInput raw;
        if (!restore) {
            const auto ext = input.extension().wstring();
            if (argc == 7) {
                if (listed(ext, video_extensions))
                    throw std::runtime_error("Omit the raw layout for a video file.");
                raw = parse_layout(std::wstring(argv[4]) + L" " + argv[5] + L" " + argv[6]);
            } else if (listed(ext, raw_extensions))
                raw = RawLayouts{}.lookup(input);
        }
        process_file(console, input, argv[3], input.filename().wstring(), restore, raw);
        return 0;
    }
    auto& help = cmd == L"--help" ? std::wcout : std::wcerr;
    help << release_name << L"\n"
            L"  --version   Show the release identifier\n"
            L"  --compress input.mov output.vheng\n"
            L"  --compress input.raw output.vheng WIDTHxHEIGHT PIXEL_FORMAT FRAME_RATE\n"
            L"  --decompress input.vheng output.raw\n"
            L"  --info input.vheng   Show the native layout from the archive header\n"
            L"  --formats   List supported software pixel formats and coding layouts\n"
            L"Restores the decoded video samples in their native layout. Audio is excluded.\n"
            L"Folder video extensions\n ";
    for (auto ext : video_extensions) help << L' ' << ext;
    help << L"\nRaw extensions using vheng-yuv.json in folder mode\n ";
    for (auto ext : raw_extensions) help << L' ' << ext;
    help << L'\n';
    return cmd == L"--help" ? 0 : 1;
}
} // namespace vheng::ui

int wmain(int argc, wchar_t** argv) {
    // Probe messages must not interrupt a live status line.
#if VHENG_SENSORS
    DWORD mode{};
    if (GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode))
#endif
        av_log_set_level(AV_LOG_ERROR);
    try {
        if (argc > 1) return vheng::ui::command_line(argc, argv);
        // Only the interactive folder picker requires COM.
        const auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (FAILED(com)) throw std::runtime_error("Cannot initialize the folder picker.");
        struct Session {
            ~Session() { CoUninitialize(); }
        } session;
        return vheng::ui::run(vheng::ui::settings_path());
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
