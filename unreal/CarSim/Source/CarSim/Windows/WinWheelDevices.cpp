#include "WinWheelDevices.h"

#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"

namespace
{
    FString DeviceId(const GUID& Id)
    {
        return BytesToHex(reinterpret_cast<const uint8*>(&Id), sizeof(Id));
    }

    struct FReader
    {
        IDirectInputDevice8W* Device = nullptr;
        HWND Window = nullptr;
        FString Id;
        float Min[8]{}, Span[8]{};

        void Close()
        {
            if (Device) {
                Device->Unacquire();
                Device->Release();
                Device = nullptr;
            }
        }
        ~FReader() { Close(); }

        bool Open(IDirectInput8W& Input, const GUID& Guid, HWND Handle)
        {
            Close();
            if (FAILED(Input.CreateDevice(Guid,&Device,nullptr))) return false;
            // Foreground, nonexclusive input only. No effects or gain changes.
            if (FAILED(Device->SetDataFormat(&c_dfDIJoystick2)) ||
                FAILED(Device->SetCooperativeLevel(Handle, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE))) {
                Close();
                return false;
            }
            Window = Handle;
            Id = DeviceId(Guid);
            for (int32 I=0; I<8; ++I) {
                DIPROPRANGE Range{};
                Range.diph.dwSize = sizeof(Range);
                Range.diph.dwHeaderSize = sizeof(Range.diph);
                Range.diph.dwHow = DIPH_BYOFFSET;
                Range.diph.dwObj = I * sizeof(LONG);
                const bool Known = SUCCEEDED(Device->GetProperty(DIPROP_RANGE,&Range.diph)) &&
                    Range.lMax > Range.lMin && Range.lMin != DIPROPRANGE_NOMIN && Range.lMax != DIPROPRANGE_NOMAX;
                Min[I] = Known ? float(Range.lMin) : 0.f;
                Span[I] = Known ? float(Range.lMax) - Min[I] : 65535.f;
            }
            if (FAILED(Device->Acquire())) {
                Close();
                return false;
            }
            return true;
        }

        bool Read(float* Axes, bool* Buttons)
        {
            DIJOYSTATE2 State{};
            if (FAILED(Device->Poll()) || FAILED(Device->GetDeviceState(sizeof(State),&State))) {
                Close();
                return false;
            }
            const LONG Values[] = {State.lX,State.lY,State.lZ,State.lRx,State.lRy,State.lRz,
                                   State.rglSlider[0],State.rglSlider[1]};
            for (int32 I=0; I<8; ++I)
                Axes[I] = FMath::Clamp((float(Values[I])-Min[I])/Span[I],0.f,1.f);
            if (Buttons)
                for (int32 I=0; I<128; ++I) Buttons[I] = (State.rgbButtons[I] & 0x80) != 0;
            return true;
        }
    };
}

struct FWinWheelDevices::FNative
{
    IDirectInput8W* Input = nullptr;
    TMap<FString,GUID> Ids;
    FReader Wheel, Pedals;

    ~FNative()
    {
        Wheel.Close();
        Pedals.Close();
        if (Input) Input->Release();
    }

    static BOOL CALLBACK Found(const DIDEVICEINSTANCEW* Info, void* Context)
    {
        auto& Owner = *static_cast<FWinWheelDevices*>(Context);
        const FString Id = DeviceId(Info->guidInstance);
        const FString Name(Info->tszProductName);
        const bool IsWheel = Info->guidProduct.Data1==0xc262046d || Name.Contains(TEXT("G920")) ||
            GET_DIDEVICE_TYPE(Info->dwDevType) == DI8DEVTYPE_DRIVING ||
            Name.Contains(TEXT("Wheel")) || Name.Contains(TEXT("Driving Force"));
        Owner.List.Add({Id, Name, IsWheel});
        Owner.Native->Ids.Add(Id,Info->guidInstance);
        return 1;
    }

    bool ReadDevice(FReader& Reader, HWND Handle, const FString& Id, float* Axes, bool* Buttons)
    {
        const GUID* Guid = Ids.Find(Id);
        if (!Guid || !Input) return false;
        if ((!Reader.Device || Reader.Window != Handle || Reader.Id != Id) &&
            !Reader.Open(*Input,*Guid,Handle)) return false;
        return Reader.Read(Axes,Buttons);
    }
};

FWinWheelDevices::FWinWheelDevices() : Native(MakeUnique<FNative>()) {}
FWinWheelDevices::~FWinWheelDevices() = default;

void FWinWheelDevices::Release()
{
    Native->Wheel.Close();
    Native->Pedals.Close();
}

bool FWinWheelDevices::Enumerate()
{
    Release();
    List.Reset();
    Native->Ids.Reset();
    if (!Native->Input && FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION,
        IID_IDirectInput8W, reinterpret_cast<void**>(&Native->Input),nullptr))) return false;
    if (FAILED(Native->Input->EnumDevices(DI8DEVCLASS_GAMECTRL,&FNative::Found,this,DIEDFL_ATTACHEDONLY)))
        return false;
    List.StableSort([](const FDevice& A, const FDevice& B) {
        if (A.Name.Contains(TEXT("G920")) != B.Name.Contains(TEXT("G920")))
            return A.Name.Contains(TEXT("G920"));
        return A.Preferred && !B.Preferred;
    });
    return true;
}

bool FWinWheelDevices::Read(const FString& WheelId, const FString& PedalId, FWheelSample& Result)
{
    HWND Handle = GetForegroundWindow();
    DWORD Process = 0;
    if (!Handle || !GetWindowThreadProcessId(Handle,&Process) || Process != GetCurrentProcessId() ||
        IsIconic(Handle)) return false;

    if (!Native->ReadDevice(Native->Wheel,Handle,WheelId,Result.Wheel,Result.Buttons)) return false;
    if (PedalId.IsEmpty()) {
        FMemory::Memcpy(Result.Pedals,Result.Wheel,sizeof(Result.Wheel));
        return true;
    }
    return Native->ReadDevice(Native->Pedals,Handle,PedalId,Result.Pedals,nullptr);
}
