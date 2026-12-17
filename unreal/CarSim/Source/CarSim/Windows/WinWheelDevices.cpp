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
    constexpr EWheelForceResult ForceResult(HRESULT Result)
    {
        if (Result==DIERR_INPUTLOST || Result==DIERR_NOTACQUIRED || Result==DIERR_OTHERAPPHASPRIO)
            return EWheelForceResult::Interrupted;
        return SUCCEEDED(Result) && Result!=DI_DOWNLOADSKIPPED ? EWheelForceResult::Sent : EWheelForceResult::Failed;
    }
    static_assert(ForceResult(DIERR_INPUTLOST)==EWheelForceResult::Interrupted);
    static_assert(ForceResult(DIERR_NOTACQUIRED)==EWheelForceResult::Interrupted);
    static_assert(ForceResult(DIERR_GENERIC)==EWheelForceResult::Failed);

    FString DeviceId(const GUID& Id)
    {
        return BytesToHex(reinterpret_cast<const uint8*>(&Id), sizeof(Id));
    }

    struct FReader
    {
        IDirectInputDevice8W* Device = nullptr;
        IDirectInputEffect* Motor = nullptr;
        DIPROPDWORD Center{};
        bool RestoreCenter = false, Playing = false;
        HWND Window = nullptr;
        FString Id;
        double Min[8]{}, Span[8]{};

        void Close()
        {
            if (Device) {
                if (Motor) {
                    Motor->Stop();
                    Motor->Release();
                    Motor=nullptr;
                    Playing=false;
                }
                Device->Unacquire();
                if (RestoreCenter) {
                    Device->SetProperty(DIPROP_AUTOCENTER,&Center.diph);
                    RestoreCenter=false;
                }
                Device->Release();
                Device = nullptr;
            }
        }
        ~FReader() { Close(); }

        bool PrepareMotor()
        {
            DIDEVCAPS Caps{};
            Caps.dwSize=sizeof(Caps);
            DIDEVICEOBJECTINSTANCEW Axis{};
            Axis.dwSize=sizeof(Axis);
            if (FAILED(Device->GetCapabilities(&Caps)) || !(Caps.dwFlags & DIDC_FORCEFEEDBACK) ||
                FAILED(Device->GetObjectInfo(&Axis,DIJOFS_X,DIPH_BYOFFSET)) ||
                !(Axis.dwFlags & DIDOI_FFACTUATOR)) return false;

            Center.diph={sizeof(Center),sizeof(Center.diph),0,DIPH_DEVICE};
            const HRESULT Status=Device->GetProperty(DIPROP_AUTOCENTER,&Center.diph);
            if (Status==DIERR_UNSUPPORTED) return true;
            if (FAILED(Status)) return false;
            if (Center.dwData==DIPROPAUTOCENTER_ON) {
                DIPROPDWORD Off=Center;
                Off.dwData=DIPROPAUTOCENTER_OFF;
                if (FAILED(Device->SetProperty(DIPROP_AUTOCENTER,&Off.diph))) return false;
                RestoreCenter=true;
            }
            return true;
        }

        bool CreateMotor()
        {
            DWORD Axis=DIJOFS_X;
            LONG Direction=0; // single-axis DirectInput uses a signed magnitude
            DICONSTANTFORCE Constant{};
            DIEFFECT Effect{};
            Effect.dwSize=sizeof(Effect);
            Effect.dwFlags=DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
            Effect.dwDuration=150000; // microseconds, expires even if the game stalls
            Effect.dwGain=DI_FFNOMINALMAX;
            Effect.dwTriggerButton=DIEB_NOTRIGGER;
            Effect.cAxes=1;
            Effect.rgdwAxes=&Axis;
            Effect.rglDirection=&Direction;
            Effect.cbTypeSpecificParams=sizeof(Constant);
            Effect.lpvTypeSpecificParams=&Constant;
            return SUCCEEDED(Device->CreateEffect(GUID_ConstantForce,&Effect,&Motor,nullptr)) && Motor;
        }

        bool Open(IDirectInput8W& Input, const GUID& Guid, HWND Handle, bool Force)
        {
            Close();
            if (FAILED(Input.CreateDevice(Guid,&Device,nullptr))) return false;
            const DWORD Access=Force ? DISCL_EXCLUSIVE : DISCL_NONEXCLUSIVE;
            if (FAILED(Device->SetDataFormat(&c_dfDIJoystick2)) ||
                FAILED(Device->SetCooperativeLevel(Handle, DISCL_FOREGROUND | Access)) ||
                (Force && !PrepareMotor())) {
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
                Min[I] = Known ? double(Range.lMin) : 0.f;
                Span[I] = Known ? double(Range.lMax) - Min[I] : 65535.f;
            }
            if (FAILED(Device->Acquire()) || (Force && !CreateMotor())) {
                Close();
                return false;
            }
            return true;
        }

        bool Read(float* Axes, bool* Buttons)
        {
            DIJOYSTATE2 State{};
            auto Sample = [&]() {
                const HRESULT Result = Device->Poll();
                return FAILED(Result) ? Result : Device->GetDeviceState(sizeof(State),&State);
            };
            HRESULT Result = Sample();
            if ((Result==DIERR_INPUTLOST || Result==DIERR_NOTACQUIRED) && SUCCEEDED(Device->Acquire()))
                Result = Sample();
            if (FAILED(Result)) {
                Close();
                return false;
            }
            const LONG Values[] = {State.lX,State.lY,State.lZ,State.lRx,State.lRy,State.lRz,
                                   State.rglSlider[0],State.rglSlider[1]};
            for (int32 I=0; I<8; ++I)
                Axes[I] = float(FMath::Clamp((double(Values[I])-Min[I])/Span[I],0.,1.));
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
        const bool G920 = Info->guidProduct.Data1==0xc262046d || Name.Contains(TEXT("G920"));
        const bool IsWheel = G920 ||
            GET_DIDEVICE_TYPE(Info->dwDevType) == DI8DEVTYPE_DRIVING ||
            Name.Contains(TEXT("Wheel")) || Name.Contains(TEXT("Driving Force"));
        Owner.List.Add({Id, Name, IsWheel, G920});
        Owner.Native->Ids.Add(Id,Info->guidInstance);
        return 1;
    }

    bool ReadDevice(FReader& Reader, HWND Handle, const FString& Id, float* Axes, bool* Buttons, bool Force=false)
    {
        const GUID* Guid = Ids.Find(Id);
        if (!Guid || !Input) return false;
        if (!Reader.Device || Reader.Window!=Handle || Reader.Id!=Id || (Reader.Motor!=nullptr)!=Force) {
            if (!Reader.Open(*Input,*Guid,Handle,Force) &&
                (!Force || !Reader.Open(*Input,*Guid,Handle,false))) return false;
        }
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

bool FWinWheelDevices::IsG920(const FString& Id) const
{
    return List.ContainsByPredicate([&](const FDevice& Item){ return Item.Id==Id && Item.G920; });
}

bool FWinWheelDevices::ForceReady() const
{
    return Native->Wheel.Motor!=nullptr;
}

EWheelForceResult FWinWheelDevices::SetForce(float Torque)
{
    auto& Wheel=Native->Wheel;
    if (!Wheel.Motor) return EWheelForceResult::Failed;
    if (GetForegroundWindow()!=Wheel.Window || IsIconic(Wheel.Window)) return EWheelForceResult::Interrupted;
    const float Limit=FWheelForce::MaxPercent*.01f;
    DICONSTANTFORCE Constant{};
    if (FMath::IsFinite(Torque))
        Constant.lMagnitude=FMath::RoundToInt(FMath::Clamp(Torque,-Limit,Limit)*DI_FFNOMINALMAX);
    if (!Constant.lMagnitude) {
        const auto Result=Wheel.Playing ? ForceResult(Wheel.Motor->Stop()) : EWheelForceResult::Sent;
        Wheel.Playing=false;
        return Result;
    }
    DIEFFECT Effect{};
    Effect.dwSize=sizeof(Effect);
    Effect.dwFlags=DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
    Effect.cbTypeSpecificParams=sizeof(Constant);
    Effect.lpvTypeSpecificParams=&Constant;
    const auto Result=ForceResult(Wheel.Motor->SetParameters(&Effect,DIEP_TYPESPECIFICPARAMS | DIEP_START));
    Wheel.Playing=Result==EWheelForceResult::Sent;
    return Result;
}

bool FWinWheelDevices::Read(const FString& WheelId, const FString& PedalId, FWheelSample& Result, bool RequestForce)
{
    HWND Handle = GetForegroundWindow();
    DWORD Process = 0;
    if (!Handle || !GetWindowThreadProcessId(Handle,&Process) || Process != GetCurrentProcessId() ||
        IsIconic(Handle)) return false;

    if (!Native->ReadDevice(Native->Wheel,Handle,WheelId,Result.Wheel,Result.Buttons,
        RequestForce && IsG920(WheelId))) return false;
    if (PedalId.IsEmpty()) {
        FMemory::Memcpy(Result.Pedals,Result.Wheel,sizeof(Result.Wheel));
        return true;
    }
    return Native->ReadDevice(Native->Pedals,Handle,PedalId,Result.Pedals,nullptr);
}
