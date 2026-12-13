#pragma once

#include "Engine/GameViewportClient.h"
#include "Slate/SceneViewport.h"

namespace CarGamepadTest
{
    inline constexpr float StickForward = 1.f;
    inline constexpr float StickBack = -1.f;

    // Inject the controller's physical axis sign before Slate converts it for
    // PlayerInput. In particular, the scene viewport negates Gamepad_RightY.
    inline void SendAxis(FSceneViewport& Viewport, const FKey& Key, float Value)
    {
        const FAnalogInputEvent Event(Key,FModifierKeysState(),0u,false,0,0,Value);
        Viewport.OnAnalogValueChanged(FGeometry(),Event);
    }
}
