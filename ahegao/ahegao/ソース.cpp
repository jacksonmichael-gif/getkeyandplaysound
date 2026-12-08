#ifdef __windows__
#include <windows.h>
#include <direct.h>
#include <iostream>
#include <string>
#include <nlohmann/json.hpp>
#include <fstream>
#include <dsound.h>
#include <algorithm>
HANDLE devicehandle;
std::unordered_map<std::string, std::string> keyToVoice;
LPDIRECTSOUND8 g_pDS = nullptr;
std::unordered_map<std::string, LPDIRECTSOUNDBUFFER> keyToBuffer;
std::string profiles;

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_INPUT) {
        UINT dwSize = 0;
        GetRawInputData((HRAWINPUT)lParam, RID_INPUT, NULL, &dwSize, sizeof(RAWINPUTHEADER));
        BYTE* lpb = new BYTE[dwSize];
        if (lpb == nullptr)  return 0;

        if (GetRawInputData((HRAWINPUT)lParam, RID_INPUT, lpb, &dwSize, sizeof(RAWINPUTHEADER)) == dwSize) {
            RAWINPUT* raw = (RAWINPUT*)lpb;
            static bool done = false;
            if (!done) {
                if (raw->header.dwType == RIM_TYPEKEYBOARD) {
                    devicehandle = raw->header.hDevice;
					printf("�o�^���܂���\ndevicehandle: %p\n", devicehandle);//��s��printf()�͈��!<-as�搶
                    done = true;
                }
            }
            if (raw->header.dwType == RIM_TYPEKEYBOARD &&devicehandle == raw->header.hDevice) {
                std::string keycode = std::to_string(raw->data.keyboard.VKey);
                    auto it = keyToBuffer.find(keycode);
                    if (it != keyToBuffer.end()) {
                        if (!raw->data.keyboard.Flags) {
                            std::cout << "device: " << raw->header.hDevice << std::endl;
                            std::cout << "KeyCode: " << keycode << std::endl;
                            //it->second->SetVolume(DSBVOLUME_MAX); // �ő剹��(��������p)
                            it->second->SetCurrentPosition(0); // �擪����Đ�
                            auto ds = it->second->Play(0, 0, 0);
                            DWORD status;
                            it->second->GetStatus(&status);
                            if (FAILED(ds)) {
                                std::cerr << "�T�E���h�̍Đ��Ɏ��s���܂���: HRESULT=" << std::hex << ds << std::endl;
                            }
                            //std::cout << "PlayingSound: " << voicepath_json[(std::string)codetokey_json[keycode]] << std::endl;//<=����͓��삪�x���e�X�g�p�r�ł̂ݗL����
                        }
                    }
                    else {
						std::cout << "�o�^����Ă��Ȃ��L�[�ł��A�L���ɂ������ꍇ��json�t�@�C���ɏ��������Ă�������:�L�[�R�[�h" << raw->data.keyboard.VKey << std::endl;
                    }
            }
        }
        delete[] lpb;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}
bool InitDirectSound(HWND hwnd) {
    if (FAILED(DirectSoundCreate8(NULL, &g_pDS, NULL))) return false;
    if (FAILED(g_pDS->SetCooperativeLevel(hwnd, DSSCL_PRIORITY))) return false;
    return true;
}
LPDIRECTSOUNDBUFFER8 LoadWAVToBuffer(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary);
    if (!file) {
        std::cerr << "�t�@�C�����J���܂���: " << filename << std::endl;
        return nullptr;
    }

    char chunkId[5] = {};
    DWORD chunkSize;
    char format[5] = {};
    file.read(chunkId, 4); file.read((char*)&chunkSize, 4); file.read(format, 4);
    chunkId[4] = '\0'; format[4] = '\0';

    if (strcmp(chunkId, "RIFF") != 0 || strcmp(format, "WAVE") != 0) {
        std::cerr << "RIFF/WAVE �w�b�_���s���ł�" << std::endl;
        return nullptr;
    }

    WAVEFORMATEX wf = {};
    BYTE* audioData = nullptr;
    DWORD dataSize = 0;

    while (file.read(chunkId, 4)) {
        chunkId[4] = '\0';
        file.read((char*)&chunkSize, 4);
        std::streampos chunkStart = file.tellg();

        if (strcmp(chunkId, "fmt ") == 0) {
            DWORD fmtReadSize = std::min<DWORD>(chunkSize, sizeof(WAVEFORMATEX));
            file.read((char*)&wf, fmtReadSize);
            file.seekg(chunkStart + static_cast<std::streamoff>(chunkSize), std::ios::beg);
        }
        else if (strcmp(chunkId, "data") == 0) {
            audioData = new BYTE[chunkSize];
            file.read((char*)audioData, chunkSize);
            dataSize = chunkSize;
        }
        else {
            file.seekg(chunkStart + static_cast<std::streamoff>((chunkSize + 1) & ~1), std::ios::beg);
        }
    }

    if (!audioData || dataSize == 0) {
        std::cerr << "data �`�����N��������Ȃ����A�T�C�Y�� 0 �ł�" << std::endl;
        return nullptr;
    }

    DSBUFFERDESC dsbd = {};
    dsbd.dwSize = sizeof(DSBUFFERDESC);
    dsbd.dwFlags = DSBCAPS_CTRLVOLUME | DSBCAPS_GLOBALFOCUS;
    dsbd.dwBufferBytes = dataSize;
    dsbd.lpwfxFormat = &wf;

    LPDIRECTSOUNDBUFFER pBuffer = nullptr;
    if (FAILED(g_pDS->CreateSoundBuffer(&dsbd, &pBuffer, NULL))) {
        std::cerr << "CreateSoundBuffer �Ɏ��s���܂���" << std::endl;
        delete[] audioData;
        return nullptr;
    }

    void* ptr1; DWORD size1;
    if (SUCCEEDED(pBuffer->Lock(0, dataSize, &ptr1, &size1, NULL, NULL, 0))) {
        memcpy(ptr1, audioData, size1);
        pBuffer->Unlock(ptr1, size1, NULL, 0);
    }
    else {
        std::cerr << "�o�b�t�@�̃��b�N�Ɏ��s���܂���" << std::endl;
        pBuffer->Release();
        delete[] audioData;
        return nullptr;
    }

    delete[] audioData;

    // IDirectSoundBuffer8 �ɃA�b�v�O���[�h
    LPDIRECTSOUNDBUFFER8 pBuffer8 = nullptr;
    if (SUCCEEDED(pBuffer->QueryInterface(IID_IDirectSoundBuffer8, (void**)&pBuffer8))) {
        pBuffer->Release();
        return pBuffer8;
    }
    else {
        std::cerr << "IDirectSoundBuffer8 �ւ̃L���X�g�Ɏ��s���܂���" << std::endl;
        pBuffer->Release();
        return nullptr;
    }
}

int main() {
    std::cout << "�����ݒ蒆" << std::endl;
    // �E�B���h�E�N���X�o�^
    WNDCLASS wc = { 0 };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpszClassName = L"RawInputClass";
    RegisterClass(&wc);

    // ��\���E�B���h�E�쐬
    HWND hwnd = CreateWindowEx(0, L"RawInputClass", L"RawInputWindow", 0,
        0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL);

    // DirectSound������
    InitDirectSound(hwnd);
    if (!InitDirectSound(hwnd)) {
        std::cerr << "DirectSound�̏������Ɏ��s���܂���" << std::endl;
        return -1;
    }
    std::string profiles;
    nlohmann::json profilesjson;
    bool isdefault = false;
    printf("�f�t�H���g�̃v���t�@�C�����g�p���܂����Hy->1/n->0\n");
    std::cin >> isdefault;
    if (isdefault) {
        profiles = "defaultprofile";
        std::string profilepath = "./profiles/" + profiles + "/path.json";
        std::ifstream profile_json(profilepath);

        if (!profile_json.is_open()) {
            std::cerr << "�f�t�H���g�v���t�@�C�����J���܂���: " << profilepath << std::endl;
        }

        try {
            profilesjson = nlohmann::json::parse(profile_json);
        }
        catch (nlohmann::json::parse_error& e) {
            std::cerr << "�f�t�H���g�v���t�@�C����JSON�p�[�X�G���[: " << e.what() << std::endl;
        }
    }
    while (!isdefault) {
        std::cout << "�ǂ̃v���t�@�C�����g�p���܂����H" << std::endl;
        std::cin >> profiles;

        std::string profilepath = "./profiles/" + profiles + "/path.json";
        std::ifstream profile_json(profilepath);

        if (!profile_json.is_open()) {
            std::cerr << "�t�@�C�����J���܂���: " << profilepath << std::endl;
            continue; // �ē��͂�
        }

        try {
            profilesjson = nlohmann::json::parse(profile_json);
            break; // ���������烋�[�v�𔲂���
        }
        catch (nlohmann::json::parse_error& e) {
            std::cerr << "JSON�p�[�X�G���[: " << e.what() << std::endl;
            continue; // �ē��͂�
        }
    }

    // profilesjson ���g���������֐i��
    for (const auto& item : profilesjson.items()) {
        std::cout << "profilesitems" << std::endl;
        std::string keycode = item.key();
        std::string profilewavspath =item.value();
        profilewavspath = "./profiles/" + profilewavspath;
        std::cout << "�o�^: " << keycode << " �� " << profilewavspath << std::endl;

        LPDIRECTSOUNDBUFFER buffer = LoadWAVToBuffer(profilewavspath);
        if (buffer) {
            keyToBuffer[keycode] = buffer;
            std::cout << "�o�b�t�@�o�^����: " << keycode << std::endl;
        }
        else {
            std::cerr << "�o�b�t�@�쐬���s: " << profilewavspath << std::endl;
        }
    }
    std::cout << "���͂���f�o�C�X��o�^���Ă�������" << std::endl;
    // RawInput�f�o�C�X�o�^
    RAWINPUTDEVICE rid;
    rid.usUsagePage = 0x01; // Generic desktop controls
    rid.usUsage = 0x06;     // Keyboard
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));


    // ���b�Z�[�W���[�v
    while (true) {
        MSG msg;
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        // ���̏���������΂����ɓ����
    }

    return 0;
}
#endif
#ifdef __linux__
#include <linux/input.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <poll.h>
#include <signal.h>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstring>
#include <cerrno>
#include <limits.h>
#include <dirent.h>

namespace fs = std::filesystem;

static std::string executable_directory() {
    char path[PATH_MAX];
    ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (length < 0) {
        return fs::current_path().string();
    }
    path[length] = '\0';
    return fs::path(path).parent_path().string();
}

static fs::path find_profiles_directory() {
    std::vector<fs::path> candidates = {
        fs::current_path() / "profiles",
        fs::current_path() / "ahegao/toplayvoice/profiles",
        fs::path(executable_directory()) / "profiles",
        fs::path(executable_directory()) / "../toplayvoice/profiles"
    };

    for (const fs::path& candidate : candidates) {
        std::error_code error;
        fs::path resolved = fs::absolute(candidate, error);
        if (!error && fs::is_directory(resolved)) {
            return resolved;
        }
    }
    return fs::current_path() / "profiles";
}

static fs::path resolve_profile_wav(const fs::path& base,
                                    const fs::path& profile_directory,
                                    const std::string& profile_name,
                                    const std::string& value) {
    fs::path relative(value);
    if (relative.is_absolute()) {
        return fs::exists(relative) ? relative : fs::path();
    }

    fs::path without_dot = relative;
    if (!relative.empty() && relative.begin()->string() == ".") {
        fs::path stripped;
        bool first = true;
        for (const fs::path& part : relative) {
            if (first) {
                first = false;
                continue;
            }
            stripped /= part;
        }
        without_dot = stripped;
    }

    std::vector<fs::path> candidates = {
        base / relative,
        base / without_dot,
        base / profile_name / without_dot,
        profile_directory / without_dot,
        profile_directory / relative
    };

    for (const fs::path& candidate : candidates) {
        std::error_code error;
        fs::path resolved = fs::absolute(candidate, error);
        if (!error && fs::is_regular_file(resolved)) {
            return resolved;
        }
    }
    return fs::path();
}

static bool device_has_key_events(int fd) {
    unsigned long event_bits[EV_MAX / (sizeof(unsigned long) * 8) + 1] = {};
    if (ioctl(fd, EVIOCGBIT(0, sizeof(event_bits)), event_bits) < 0) {
        return false;
    }
    if (!(event_bits[EV_KEY / (sizeof(unsigned long) * 8)] &
          (1UL << (EV_KEY % (sizeof(unsigned long) * 8))))) {
        return false;
    }

    char name[256] = {};
    if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) >= 0) {
        std::cerr << "Using input device: " << name << '\n';
    }
    return true;
}

static std::vector<int> open_key_devices() {
    std::vector<int> devices;
    DIR* directory = opendir("/dev/input");
    if (!directory) {
        std::cerr << "Cannot open /dev/input: " << std::strerror(errno) << '\n';
        return devices;
    }

    dirent* entry;
    while ((entry = readdir(directory)) != nullptr) {
        if (std::strncmp(entry->d_name, "event", 5) != 0) {
            continue;
        }
        std::string path = std::string("/dev/input/") + entry->d_name;
        int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            if (errno == EACCES || errno == EPERM) {
                std::cerr << "Permission denied: " << path
                          << " (add your user to the input group)\n";
            }
            continue;
        }
        if (device_has_key_events(fd)) {
            devices.push_back(fd);
        } else {
            close(fd);
        }
    }
    closedir(directory);
    return devices;
}

static int linux_ev_to_windows_vk(unsigned int ev_code) {
    if (ev_code >= KEY_A && ev_code <= KEY_Z) {
        return 65 + (ev_code - KEY_A);
    }
    if (ev_code >= KEY_1 && ev_code <= KEY_9) {
        return 49 + (ev_code - KEY_1);
    }
    if (ev_code == KEY_0) {
        return 48;
    }
    if (ev_code >= KEY_F1 && ev_code <= KEY_F12) {
        return 112 + (ev_code - KEY_F1);
    }

    switch (ev_code) {
        case KEY_BACKSPACE: return 8;
        case KEY_TAB: return 9;
        case KEY_ENTER: return 13;
        case KEY_ESC: return 27;
        case KEY_SPACE: return 32;
        case KEY_LEFT: return 37;
        case KEY_UP: return 38;
        case KEY_RIGHT: return 39;
        case KEY_DOWN: return 40;
        case KEY_INSERT: return 45;
        case KEY_DELETE: return 46;
        case KEY_LEFTCTRL: return 17;
        case KEY_RIGHTCTRL: return 17;
        case KEY_LEFTALT: return 18;
        case KEY_RIGHTALT: return 18;
        case KEY_LEFTSHIFT: return 16;
        case KEY_RIGHTSHIFT: return 16;
        case KEY_SEMICOLON: return 186;
        case KEY_EQUAL: return 187;
        case KEY_COMMA: return 188;
        case KEY_MINUS: return 189;
        case KEY_DOT: return 190;
        case KEY_SLASH: return 191;
        case KEY_GRAVE: return 192;
        case KEY_LEFTBRACE: return 219;
        case KEY_BACKSLASH: return 220;
        case KEY_RIGHTBRACE: return 221;
        case KEY_APOSTROPHE: return 222;
        default: return 0;
    }
}

static void play_wav(const fs::path& path) {
    pid_t pid = fork();
    if (pid < 0) {
        std::perror("fork");
        return;
    }
    if (pid == 0) {
        execlp("paplay", "paplay", path.c_str(), nullptr);
        execlp("pw-play", "pw-play", path.c_str(), nullptr);
        execlp("aplay", "aplay", path.c_str(), nullptr);
        _exit(127);
    }
}

int main() {
    fs::path profiles_directory = find_profiles_directory();
    std::string profile_name;
    std::cout << "Use the default profile? (1=yes, 0=no): ";
    bool use_default = false;
    std::cin >> use_default;

    if (use_default) {
        profile_name = "defaultprofile";
    } else {
        std::cout << "Profile name: ";
        std::cin >> profile_name;
    }

    fs::path profile_directory = profiles_directory / profile_name;
    fs::path profile_json_path = profile_directory / "path.json";
    std::ifstream profile_file(profile_json_path);
    if (!profile_file.is_open()) {
        std::cerr << "Cannot open profile JSON: " << profile_json_path << '\n';
        std::cerr << "Profiles directory: " << profiles_directory << '\n';
        return 1;
    }

    nlohmann::json profile;
    try {
        profile = nlohmann::json::parse(profile_file);
    } catch (const nlohmann::json::exception& error) {
        std::cerr << "Cannot parse profile JSON: " << error.what() << '\n';
        return 1;
    }

    std::unordered_map<std::string, fs::path> linux_key_to_wav;
    for (const auto& item : profile.items()) {
        if (!item.value().is_string()) {
            continue;
        }
        fs::path wav = resolve_profile_wav(profiles_directory, profile_directory,
                                           profile_name, item.value().get<std::string>());
        if (wav.empty()) {
            std::cerr << "Cannot find sound for key " << item.key()
                      << ": " << item.value().get<std::string>() << '\n';
            continue;
        }
        linux_key_to_wav[item.key()] = wav;
        std::cout << "Registered key " << item.key() << " -> " << wav << '\n';
    }

    std::vector<int> devices = open_key_devices();
    if (devices.empty()) {
        std::cerr << "No accessible keyboard event device found.\n";
        return 1;
    }

    signal(SIGCHLD, SIG_IGN);
    std::cout << "Listening for key input...\n";

    while (true) {
        std::vector<pollfd> pfds;
        pfds.reserve(devices.size());
        for (int fd : devices) {
            pfds.push_back({fd, POLLIN, 0});
        }

        if (poll(pfds.data(), pfds.size(), -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            std::perror("poll");
            break;
        }

        for (const pollfd& descriptor : pfds) {
            if (!(descriptor.revents & POLLIN)) {
                continue;
            }

            input_event event;
            while (read(descriptor.fd, &event, sizeof(event)) == sizeof(event)) {
                if (event.type != EV_KEY || event.value != 1) {
                    continue;
                }

                int windows_vk = linux_ev_to_windows_vk(event.code);
                auto found = linux_key_to_wav.end();
                if (windows_vk != 0) {
                    found = linux_key_to_wav.find(std::to_string(windows_vk));
                }
                if (found == linux_key_to_wav.end()) {
                    found = linux_key_to_wav.find(std::to_string(event.code));
                }
                if (found != linux_key_to_wav.end()) {
                    std::cout << "Key " << event.code << " -> "
                              << found->second << '\n';
                    play_wav(found->second);
                }
            }
        }
    }

    for (int fd : devices) {
        close(fd);
    }
    return 0;
}
#endif