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

#endif