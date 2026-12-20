#include "o2/stdafx.h"

#ifdef PLATFORM_WASM

#include "o2/Application/Application.h"
#include "o2/Application/Input.h"
#include "o2/Application/WebAssembly/WasmKeyboard.h"
#include "o2/Events/EventSystem.h"
#include "o2/Render/Platforms/WebAssembly/OpenGL.h"
#include "o2/Utils/Debug/Log/LogStream.h"
#include "o2/Utils/FileSystem/FileSystem.h"

#include <emscripten.h>
#include <emscripten/html5.h>
#include <cstring>

// While a pointer is captured the browser keeps sending its move/up events to the canvas even
// outside the window — without it a mouseup beyond the window edge is never delivered at all
// and the cursor stays stuck "pressed". The capture auto-releases on pointerup.
// The same click focuses the canvas, so key events reach the page even when the game runs
// inside an iframe.
// The right button is driven by pointer events with pointer capture instead of
// mouse events: macOS browsers swallow the button-2 mouseup around the
// contextmenu sequence, so an RMB press delivered via mousedown often never got
// its release. Captured pointerup is delivered reliably.
EM_JS(void, o2_EnablePointerCapture, (), {
    var canvas = document.getElementById('canvas');
    if (!canvas)
        return;
    canvas.addEventListener('pointerdown', function(e) {
        try { canvas.focus(); } catch (err) {}
        if (canvas.setPointerCapture)
        {
            try { canvas.setPointerCapture(e.pointerId); } catch (err) {}
        }
        if (e.button === 2)
            _o2_web_alt_cursor_down(e.offsetX, e.offsetY);
    });
    var altUp = function(e) {
        if (e.button === 2)
            _o2_web_alt_cursor_up();
    };
    canvas.addEventListener('pointerup', altUp);
    canvas.addEventListener('pointercancel', altUp);
});

// Keyboard events are registered on the window; when the page has HTML inputs
// (the editor's git bar) typing there must not reach the engine
EM_JS(int, o2_IsHtmlInputFocused, (), {
    var el = document.activeElement;
    if (!el)
        return 0;
    var tag = el.tagName;
    return (tag === 'INPUT' || tag === 'TEXTAREA' || el.isContentEditable) ? 1 : 0;
});

// The safe area: where the page's env(safe-area-inset-*) reaches into the canvas (the page needs viewport-fit=cover for
// it), measured now and then, or what a hosting page sets as window.o2SafeArea = {top, right, bottom, left} in CSS
// pixels of the canvas - an emulated device, or a frame that cannot see the screen's notch itself. Writes left, bottom,
// right, top
EM_JS(void, o2_ReadSafeArea, (float* out), {
    if (!Module.__o2SafeAreaRead)
    {
        Module.__o2SafeAreaRead = function() {
            var o = window.o2SafeArea;
            if (o)
                return [+o.left || 0, +o.bottom || 0, +o.right || 0, +o.top || 0];

            var s = Module.__o2SafeArea;
            if (s && s.frames-- > 0)
                return s.value;

            var probe = Module.__o2SafeAreaProbe;
            if (!probe && document.body)
            {
                probe = Module.__o2SafeAreaProbe = document.createElement('div');
                probe.style.cssText = 'position:fixed;left:0;top:0;width:0;height:0;visibility:hidden;' +
                    'pointer-events:none;padding:env(safe-area-inset-top,0px) env(safe-area-inset-right,0px) ' +
                    'env(safe-area-inset-bottom,0px) env(safe-area-inset-left,0px)';
                document.body.appendChild(probe);
            }

            var value = [0, 0, 0, 0];
            if (probe)
            {
                var cs = getComputedStyle(probe);
                var canvas = document.getElementById('canvas');
                var r = canvas ? canvas.getBoundingClientRect() : null;
                var w = window.innerWidth, h = window.innerHeight;
                var left = parseFloat(cs.paddingLeft) || 0, right = parseFloat(cs.paddingRight) || 0;
                var top = parseFloat(cs.paddingTop) || 0, bottom = parseFloat(cs.paddingBottom) || 0;
                value = r ? [Math.max(0, left - r.left), Math.max(0, bottom - (h - r.bottom)),
                             Math.max(0, right - (w - r.right)), Math.max(0, top - r.top)]
                          : [left, bottom, right, top];
            }

            Module.__o2SafeArea = { value: value, frames: 30 };
            return value;
        };
    }

    var v = Module.__o2SafeAreaRead();
    for (var i = 0; i < 4; i++)
        HEAPF32[(out >> 2) + i] = v[i];
});

namespace o2
{
    // Last character produced by each virtual key, captured from DOM keydown
    // events. EditBox consumes it via GetWasmUnicodeForKey — the browser is the
    // only place that knows the active layout (incl. Shift/AltGr/cyrillic).
    static UInt16 gVkUnicode[256] = {};

    UInt16 GetWasmUnicodeForKey(KeyboardKey code)
    {
        if (code < 0 || code >= 256)
            return 0;

        return gVkUnicode[code];
    }

    namespace
    {
        Vec2I gCanvasResolution = Vec2I(960, 640);

        float GetDeviceGraphicsScale()
        {
            float scale = (float)emscripten_get_device_pixel_ratio();
            return scale > 0.0f ? scale : 1.0f;
        }

        void SetCanvasBackingSize(const Vec2I& logicalSize, float scale)
        {
            int width = Math::Max(1, (int)Math::Round((float)logicalSize.x*scale));
            int height = Math::Max(1, (int)Math::Round((float)logicalSize.y*scale));
            emscripten_set_canvas_element_size("#canvas", width, height);
        }

        // Single-character "key" values are the typed character; named keys map to the
        // control codes the desktop backends produce. EditBox consumes this via
        // GetWasmUnicodeForKey - the browser is the only place that knows the layout
        void StoreKeyUnicode(KeyboardKey vk, const char* domKey)
        {
            if (vk < 0 || vk >= 256 || !domKey)
                return;

            unsigned char c0 = (unsigned char)domKey[0];
            if (c0 != 0 && domKey[1] == 0)
            {
                gVkUnicode[vk] = (UInt16)c0; // ASCII
                return;
            }

            // Decode a single two-byte UTF-8 sequence (cyrillic and most latin
            // extras); longer sequences are rare on keyboards - skip them
            if ((c0 & 0xE0) == 0xC0 && domKey[1] != 0 && domKey[2] == 0)
            {
                gVkUnicode[vk] = (UInt16)(((c0 & 0x1F) << 6) | ((unsigned char)domKey[1] & 0x3F));
                return;
            }

            if (std::strcmp(domKey, "Enter") == 0)     { gVkUnicode[vk] = 13; return; }
            if (std::strcmp(domKey, "Backspace") == 0) { gVkUnicode[vk] = 8; return; }

            gVkUnicode[vk] = 0;
        }

        Vec2F GetCanvasCursorPos(double x, double y)
        {
            return Vec2F((float)(x - gCanvasResolution.x * 0.5),
                         (float)(gCanvasResolution.y * 0.5 - y));
        }

        // Where the canvas sits in the page. The hosting page may put chrome
        // above or beside it (the web editor's top bar and agent panel do), and
        // the events bound to the window report window coordinates.
        Vec2F gCanvasOffset;

        void RefreshCanvasOffset()
        {
            gCanvasOffset = Vec2F((float)EM_ASM_DOUBLE({
                var c = document.getElementById('canvas');
                return c ? c.getBoundingClientRect().left : 0;
            }), (float)EM_ASM_DOUBLE({
                var c = document.getElementById('canvas');
                return c ? c.getBoundingClientRect().top : 0;
            }));
        }

        // For the handlers bound to the window rather than to the canvas
        Vec2F GetWindowCursorPos(double x, double y)
        {
            return GetCanvasCursorPos(x - gCanvasOffset.x, y - gCanvasOffset.y);
        }

        // Unhandled keys are left to the browser (EM_FALSE): consuming them would kill the
        // page shortcuts, while the handled ones must be consumed so arrows and space don't
        // scroll the page under the canvas
        EM_BOOL OnKeyDown(int, const EmscriptenKeyboardEvent* e, void*)
        {
            // Typing into the page's HTML inputs must not reach the engine
            if (o2_IsHtmlInputFocused())
                return EM_FALSE;

            KeyboardKey key = DomKeyCodeToKeyboardKey(e->code);
            if (key == 0 || !Application::IsSingletonInitialzed())
                return EM_FALSE;

            StoreKeyUnicode(key, e->key);
            o2Input.OnKeyPressed(key);
            return EM_TRUE;
        }

        EM_BOOL OnKeyUp(int, const EmscriptenKeyboardEvent* e, void*)
        {
            if (o2_IsHtmlInputFocused())
                return EM_FALSE;

            KeyboardKey key = DomKeyCodeToKeyboardKey(e->code);
            if (key == 0 || !Application::IsSingletonInitialzed())
                return EM_FALSE;

            o2Input.OnKeyReleased(key);
            return EM_TRUE;
        }

        // Leaving the tab never delivers the keyup, so everything held stays pressed forever
        EM_BOOL OnFocusLost(int, const EmscriptenFocusEvent*, void*)
        {
            if (!Application::IsSingletonInitialzed())
                return EM_FALSE;

            for (auto& key : o2Input.GetDownKeys())
                o2Input.OnKeyReleased(key.keyCode);

            return EM_FALSE;
        }

#if !IS_EDITOR
        // A hidden tab is the web's "in the background"; the editor's hidden pane stays as it is (its activation rebuilds assets)
        EM_BOOL OnVisibilityChanged(int, const EmscriptenVisibilityChangeEvent* e, void*)
        {
            if (Application::IsSingletonInitialzed())
                o2Application.SetActive(!e->hidden);

            return EM_FALSE;
        }
#endif

        // Button 2 is handled by the pointer-event path (o2_EnablePointerCapture)
        EM_BOOL OnMouseDown(int, const EmscriptenMouseEvent* e, void*)
        {
            if (!Application::IsSingletonInitialzed()) return EM_TRUE;
            RefreshCanvasOffset();   // the page may have moved the canvas since the last one
            Vec2F p = GetCanvasCursorPos(e->targetX, e->targetY);
            if (e->button == 0) o2Input.OnCursorPressed(p);
            else if (e->button == 1) o2Input.OnAlt2CursorPressed(p);
            return EM_TRUE;
        }

        EM_BOOL OnMouseUp(int, const EmscriptenMouseEvent* e, void*)
        {
            if (!Application::IsSingletonInitialzed()) return EM_TRUE;
            if (e->button == 0) o2Input.OnCursorReleased();
            else if (e->button == 1) o2Input.OnAlt2CursorReleased();
            return EM_TRUE;
        }

        EM_BOOL OnMouseMove(int, const EmscriptenMouseEvent* e, void*)
        {
            if (Application::IsSingletonInitialzed())
            {
                o2Input.OnCursorMoved(GetWindowCursorPos(e->targetX, e->targetY));

                // A mouseup that happened outside the window may never arrive: a move with the
                // button bit cleared while the cursor is still held down is that missed release
                if ((e->buttons & 1) == 0 && o2Input.IsCursorDown())
                    o2Input.OnCursorReleased();
            }
            return EM_TRUE;
        }

        EM_BOOL OnWheel(int, const EmscriptenWheelEvent* e, void*)
        {
            if (Application::IsSingletonInitialzed())
            {
                // DOM deltaY is positive when scrolling down; o2 follows the
                // Windows convention (positive = up, ~120 per notch)
                float delta = (float)-e->deltaY;
                if (e->deltaMode == DOM_DELTA_LINE)
                    delta *= 40.0f;
                o2Input.OnMouseWheel(delta * 1.2f);
            }
            return EM_TRUE;
        }

        EM_BOOL OnTouchEvent(int eventType, const EmscriptenTouchEvent* e, void*)
        {
            if (!Application::IsSingletonInitialzed()) return EM_TRUE;

            for (int i = 0; i < e->numTouches; i++)
            {
                const auto& t = e->touches[i];
                if (!t.isChanged) continue;
                Vec2F p = GetCanvasCursorPos(t.targetX, t.targetY);
                CursorId id = (CursorId)t.identifier;
                if (eventType == EMSCRIPTEN_EVENT_TOUCHSTART)      o2Input.OnCursorPressed(p, id);
                else if (eventType == EMSCRIPTEN_EVENT_TOUCHMOVE)  o2Input.OnCursorMoved(p, id);
                else /* end/cancel */                              o2Input.OnCursorReleased(id);
            }
            return EM_TRUE;
        }

        float gSafeArea[4] = { 0, 0, 0, 0 }; // left, bottom, right, top; see o2_ReadSafeArea

        EM_BOOL OnResize(int, const EmscriptenUiEvent*, void*)
        {
            EM_ASM({ if (Module.__o2SafeArea) Module.__o2SafeArea.frames = 0; });

            double w = 0, h = 0;
            emscripten_get_element_css_size("#canvas", &w, &h);
            Vec2I newSize((int)w, (int)h);
            if (newSize.x <= 0) newSize.x = 1;
            if (newSize.y <= 0) newSize.y = 1;

            RefreshCanvasOffset();
            float scale = GetDeviceGraphicsScale();
            bool sizeChanged = newSize != gCanvasResolution;
            bool scaleChanged = Application::IsSingletonInitialzed() &&
                                !Math::Equals(o2Application.GetGraphicsScale(), scale);
            if (sizeChanged || scaleChanged)
            {
                if (Application::IsSingletonInitialzed())
                {
                    o2Application.SetContentSize(newSize);
                    o2Application.SetWindowSize(newSize);
                }
                else
                {
                    gCanvasResolution = newSize;
                    SetCanvasBackingSize(newSize, scale);
                }
            }
            return EM_TRUE;
        }

        void MainLoopTick()
        {
            if (Application::IsSingletonInitialzed())
                o2Application.Update();
        }
    }

    extern "C" EMSCRIPTEN_KEEPALIVE void o2_web_alt_cursor_down(float x, float y)
    {
        if (Application::IsSingletonInitialzed())
            o2Input.OnAltCursorPressed(GetCanvasCursorPos(x, y));
    }

    extern "C" EMSCRIPTEN_KEEPALIVE void o2_web_alt_cursor_up()
    {
        if (Application::IsSingletonInitialzed())
            o2Input.OnAltCursorReleased();
    }

    void Application::Initialize()
    {
        BasicInitialize();
    }

    void Application::InitializePlatform()
    {
        double w = 0, h = 0;
        emscripten_get_element_css_size("#canvas", &w, &h);
        if (w <= 0 || h <= 0) { w = 960; h = 640; }
        gCanvasResolution = Vec2I((int)w, (int)h);
        mGraphicsScale = GetDeviceGraphicsScale();
        SetCanvasBackingSize(gCanvasResolution, mGraphicsScale);
        RefreshCanvasOffset();

        emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnKeyDown);
        emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnKeyUp);
        emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnFocusLost);
#if !IS_EDITOR
        emscripten_set_visibilitychange_callback(nullptr, EM_TRUE, OnVisibilityChanged);
#endif
        emscripten_set_mousedown_callback("#canvas", nullptr, EM_TRUE, OnMouseDown);
        emscripten_set_mouseup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnMouseUp);
        emscripten_set_mousemove_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnMouseMove);
        emscripten_set_wheel_callback("#canvas", nullptr, EM_TRUE, OnWheel);
        emscripten_set_touchstart_callback("#canvas", nullptr, EM_TRUE, OnTouchEvent);
        emscripten_set_touchend_callback("#canvas", nullptr, EM_TRUE, OnTouchEvent);
        emscripten_set_touchmove_callback("#canvas", nullptr, EM_TRUE, OnTouchEvent);
        emscripten_set_touchcancel_callback("#canvas", nullptr, EM_TRUE, OnTouchEvent);
        emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, OnResize);

        o2_EnablePointerCapture();
    }

    void Application::Shutdown()
    {}

    void Application::Launch()
    {
        mLog->Out("Application launched!");

        OnStarted();
        onStarted.Invoke();
        o2Events.OnApplicationStarted();

        emscripten_set_main_loop(&MainLoopTick, 0, EM_TRUE);
    }

    void Application::Update()
    {
        o2_ReadSafeArea(gSafeArea);
        SetPlatformSafeAreaInsets(BorderF(gSafeArea[0], gSafeArea[1], gSafeArea[2], gSafeArea[3]));

        ProcessFrame();
    }

    void Application::SetFullscreen(bool fullscreen /*= true*/) {}
    bool Application::IsFullScreen() const { return false; }
    void Application::Maximize() {}
    bool Application::IsMaximized() const { return true; }
    void Application::SetResizible(bool resizible) {}
    bool Application::IsResizible() const { return true; }
    void Application::CheckCursorInfiniteMode() {}

    void Application::SetWindowSizePlatform(const Vec2I& size) {}

    Vec2I Application::GetWindowSize() const
    {
        return gCanvasResolution;
    }

    void Application::SetWindowPosition(const Vec2I& position) {}

    Vec2I Application::GetWindowPosition() const
    {
        return Vec2I();
    }

    void Application::SetWindowCaption(const String& caption)
    {
        EM_ASM({ document.title = UTF8ToString($0); }, caption.Data());
    }

    String Application::GetWindowCaption() const { return ""; }

    void Application::SetApplicationIcon(const String& pngPath) {}

    void Application::SetContentSize(const Vec2I& size)
    {
        gCanvasResolution = size;
        mGraphicsScale = GetDeviceGraphicsScale();
        SetCanvasBackingSize(size, mGraphicsScale);
    }

    Vec2I Application::GetContentSize() const
    {
        return gCanvasResolution;
    }

    Vec2I Application::GetScreenResolution() const
    {
        int w = EM_ASM_INT({ return window.screen.width; });
        int h = EM_ASM_INT({ return window.screen.height; });
        return Vec2I(w, h);
    }

    void Application::SetCursor(CursorType type) {}
    void Application::SetCursorPosition(const Vec2F& position) {}

    String Application::GetBinPath() const { return "/"; }
}

#endif // PLATFORM_WASM
