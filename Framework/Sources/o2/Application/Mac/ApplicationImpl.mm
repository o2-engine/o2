#include "o2/stdafx.h"

#ifdef PLATFORM_MAC
#import <Cocoa/Cocoa.h>
#import "o2/Application/Mac/RendererView.h"
#import "o2/Application/Mac/AppDelegate.h"
#include "o2/Application/Application.h"
#include "o2/Application/Mac/ApplicationPlatformWrapper.h"
#include "o2/Events/EventSystem.h"
#include "o2/Utils/Debug/Log/LogStream.h"
#include "o2/Utils/FileSystem/FileSystem.h"

// The invisible window of a recording is never kept inside the screen: its frames may be bigger than the display
@interface O2Window : NSWindow
@end

@implementation O2Window
- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(NSScreen*)screen
{
    if (getenv("O2_INVISIBLE_WINDOW"))
        return frameRect;

    return [super constrainFrameRect:frameRect toScreen:screen];
}
@end

namespace o2
{
    static bool gRunLoopZoneOpened = false;

    NSWindow* ApplicationPlatformWrapper::window;
    MTKView* ApplicationPlatformWrapper::view;
    RendererView* ApplicationPlatformWrapper::renderer;
    Vec2I ApplicationPlatformWrapper::resolution;

    void ApplicationPlatformWrapper::OnWindowResized(const Vec2I& resolution, float graphicsScale)
    {
        ApplicationPlatformWrapper::resolution = resolution;
        
        if (Application::IsSingletonInitialzed())
            o2Application.OnResized(resolution, graphicsScale);
    }
    
    void ApplicationPlatformWrapper::Deinitialize()
    {
        if (Application::IsSingletonInitialzed())
            o2Application.Deinitialize();
    }

    void Application::Initialize()
    {
        BasicInitialize();
    }
    
    void Application::InitializePlatform()
    {
        PROFILE_SAMPLE_FUNC();

        const bool background = IsBackgroundWindow();

        {
            PROFILE_SAMPLE("Create application");
            [O2Application sharedApplication];

            // Accessory keeps the app out of the Dock and the task switcher, so bringing its window up
            // doesn't pull the focus away from whatever the user is doing
            [NSApp setActivationPolicy:background ? NSApplicationActivationPolicyAccessory
                                                  : NSApplicationActivationPolicyRegular];

            if (!background)
                [NSApp activateIgnoringOtherApps:YES];

            [NSApp setDelegate:[[AppDelegate alloc] init]];
        }

        {
            PROFILE_SAMPLE("Create window");
            ApplicationPlatformWrapper::window = [[O2Window alloc] initWithContentRect:NSMakeRect(0, 0, 960, 640)
                                                                             styleMask:NSWindowStyleMaskClosable|NSWindowStyleMaskTitled|NSWindowStyleMaskResizable
                                                                               backing:NSBackingStoreBuffered defer:NO];

            [ApplicationPlatformWrapper::window setTitle: [[NSProcessInfo processInfo] processName]];

            // Test runs that capture frames from the render target need no visible window at all:
            // a transparent one that lets the mouse through never gets in the user's way
            if (background && getenv("O2_INVISIBLE_WINDOW"))
            {
                [ApplicationPlatformWrapper::window setAlphaValue:0.0];
                [ApplicationPlatformWrapper::window setIgnoresMouseEvents:YES];
                [ApplicationPlatformWrapper::window setHasShadow:NO];
                [ApplicationPlatformWrapper::window setCollectionBehavior:NSWindowCollectionBehaviorTransient | NSWindowCollectionBehaviorIgnoresCycle];
            }

            // Ordering front without making the window key: it keeps drawing, but the keyboard stays
            // where it was
            if (background)
                [ApplicationPlatformWrapper::window orderFrontRegardless];
            else
                [ApplicationPlatformWrapper::window makeKeyAndOrderFront:nil];
        }

        {
            PROFILE_SAMPLE("Create Metal view");
            ApplicationPlatformWrapper::view = [[ViewController alloc] init];
            ApplicationPlatformWrapper::view.colorPixelFormat = MTLPixelFormatRGBA8Unorm;
            ApplicationPlatformWrapper::view.device = MTLCreateSystemDefaultDevice();
        }
        
        if(!ApplicationPlatformWrapper::view.device)
        {
            o2Debug.LogError("Metal is not supported on this device");
            return;
        }

        ApplicationPlatformWrapper::renderer = [[RendererView alloc] initWithMetalKitView:ApplicationPlatformWrapper::view];
        [ApplicationPlatformWrapper::renderer mtkView:ApplicationPlatformWrapper::view drawableSizeWillChange:ApplicationPlatformWrapper::view.drawableSize];
        ApplicationPlatformWrapper::view.delegate = ApplicationPlatformWrapper::renderer;
        
        [ApplicationPlatformWrapper::window setContentView:ApplicationPlatformWrapper::view];
        [ApplicationPlatformWrapper::window setInitialFirstResponder:ApplicationPlatformWrapper::view];
        
        mGraphicsScale = [[ApplicationPlatformWrapper::view layer] contentsScale];
        
        [ApplicationPlatformWrapper::window makeFirstResponder:ApplicationPlatformWrapper::view];
    }

    void Application::Shutdown()
    {}

    void Application::SetFullscreen(bool fullscreen /*= true*/)
    {}

    void Application::CheckCursorInfiniteMode()
    {}

    void Application::Launch()
    {
        mLog->Out("Application launched!");

        {
            PROFILE_SAMPLE("Application started");
            OnStarted();
            onStarted.Invoke();
            o2Events.OnApplicationStarted();

            [(ViewController*)ApplicationPlatformWrapper::view initializeMouseTracking];
        }

        static const char runLoopZone[] = "AppKit start until the first frame";
        BeginProfileZone(runLoopZone, sizeof(runLoopZone) - 1);
        gRunLoopZoneOpened = true;

        [NSApp run];
    }

    void Application::Update()
    {
        if (gRunLoopZoneOpened)
        {
            EndProfileZone();
            gRunLoopZoneOpened = false;
        }

        // full screen on a display with a camera housing: the strip beside it is not the game's
        BorderF safeArea;
        NSWindow* window = ApplicationPlatformWrapper::window;
        if (window && ([window styleMask] & NSWindowStyleMaskFullScreen))
        {
            if (@available(macOS 12.0, *))
            {
                NSEdgeInsets insets = window.screen.safeAreaInsets;
                safeArea = BorderF((float)insets.left, (float)insets.bottom, (float)insets.right, (float)insets.top);
            }
        }
        SetPlatformSafeAreaInsets(safeArea);

        ProcessFrame();
    }

    bool Application::IsFullScreen() const
    {
        return false;
    }

    void Application::Maximize()
    {
        [ApplicationPlatformWrapper::window zoom:nil];
    }

    bool Application::IsMaximized() const
    {
        return [ApplicationPlatformWrapper::window isZoomed];
    }

    void Application::SetResizible(bool resizible)
    {
        NSWindowStyleMask currentMask = [ApplicationPlatformWrapper::window styleMask];
        if (resizible) {
            [ApplicationPlatformWrapper::window setStyleMask:currentMask | NSWindowStyleMaskResizable];
        } else {
            [ApplicationPlatformWrapper::window setStyleMask:currentMask & ~NSWindowStyleMaskResizable];
        }
    }

    bool Application::IsResizible() const
    {
        return ([ApplicationPlatformWrapper::window styleMask] & NSWindowStyleMaskResizable) != 0;
    }

    void Application::SetWindowSizePlatform(const Vec2I& size)
    {
        [ApplicationPlatformWrapper::window setContentSize:NSMakeSize(size.x, size.y)];
    }

    Vec2I Application::GetWindowSize() const
    {
        NSRect contentRect = [ApplicationPlatformWrapper::window contentRectForFrameRect:[ApplicationPlatformWrapper::window frame]];
        return Vec2I(contentRect.size.width, contentRect.size.height);
    }

    void Application::SetWindowPosition(const Vec2I& position)
    {
        [ApplicationPlatformWrapper::window setFrameOrigin:NSMakePoint(position.x, position.y)];

        if (IsBackgroundWindow())
            [ApplicationPlatformWrapper::window orderFrontRegardless];
        else
            [ApplicationPlatformWrapper::window makeKeyAndOrderFront:nil];
    }

    Vec2I Application::GetWindowPosition() const
    {
        NSRect frame = [ApplicationPlatformWrapper::window frame];
        return Vec2I(frame.origin.x, frame.origin.y);
    }

    void Application::SetWindowCaption(const String& caption)
    {
        [ApplicationPlatformWrapper::window setTitle:[NSString stringWithUTF8String:caption.Data()]];
    }

    String Application::GetWindowCaption() const
    {
        return [[ApplicationPlatformWrapper::window title] UTF8String];
    }

    void Application::SetApplicationIcon(const String& pngPath)
    {
        NSString* path = [NSString stringWithUTF8String:pngPath.Data()];
        if (![path isAbsolutePath])
            path = [[[NSFileManager defaultManager] currentDirectoryPath] stringByAppendingPathComponent:path];

        NSImage* image = [[NSImage alloc] initWithContentsOfFile:path];
        if (!image)
        {
            mLog->WarningStr("Can't load the application icon " + pngPath);
            return;
        }

        [NSApp setApplicationIconImage:image];
    }

    void Application::SetContentSize(const Vec2I& size)
    {
        [ApplicationPlatformWrapper::window setContentSize:NSMakeSize(size.x, size.y)];
    }

    Vec2I Application::GetContentSize() const
    {
        return ApplicationPlatformWrapper::resolution;
    }

    Vec2I Application::GetScreenResolution() const
    {
        NSScreen* mainScreen = [NSScreen mainScreen];
        CGSize screenSize = [mainScreen frame].size;
        return Vec2I(screenSize.width, screenSize.height);
    }

    void Application::SetCursor(CursorType type)
    {
        NSCursor* cursor = nil;
        
        switch (type)
        {
            case CursorType::AppStarting:
                cursor = [NSCursor disappearingItemCursor];
                break;
                
            case CursorType::Arrow:
                cursor = [NSCursor arrowCursor];
                break;
                
            case CursorType::Cross:
                cursor = [NSCursor crosshairCursor];
                break;
                
            case CursorType::Hand:
                cursor = [NSCursor pointingHandCursor];
                break;
                
            case CursorType::Help:
                cursor = [NSCursor contextualMenuCursor];
                break;
                
            case CursorType::IBeam:
                cursor = [NSCursor IBeamCursor];
                break;
                
            case CursorType::Icon:
                cursor = [NSCursor arrowCursor];
                break;
                
            case CursorType::No:
                cursor = [NSCursor operationNotAllowedCursor];
                break;
                
            case CursorType::SizeAll:
                cursor = [NSCursor crosshairCursor];
                break;
                
            case CursorType::SizeNeSw:
                cursor = [[NSCursor class] performSelector:@selector(_windowResizeNorthEastSouthWestCursor)];
                break;
                
            case CursorType::SizeNS:
                cursor = [[NSCursor class] performSelector:@selector(_windowResizeNorthSouthCursor)];
                break;
                
            case CursorType::SizeNwSe:
                cursor = [[NSCursor class] performSelector:@selector(_windowResizeNorthWestSouthEastCursor)];
                break;
                
            case CursorType::SizeWE:
                cursor = [[NSCursor class] performSelector:@selector(_windowResizeEastWestCursor)];
                break;
                
            case CursorType::UpArrow:
                cursor = [NSCursor arrowCursor];
                break;
                
            case CursorType::Wait:
                cursor = [NSCursor disappearingItemCursor];
                break;
                
            default:
                cursor = [NSCursor arrowCursor];
                break;
        }
        
        if (cursor)
        {
            [cursor set];
            [[ApplicationPlatformWrapper::view window] invalidateCursorRectsForView:ApplicationPlatformWrapper::view];
            [ApplicationPlatformWrapper::view addCursorRect:[ApplicationPlatformWrapper::view bounds] cursor:cursor];
        }
    }

    void Application::SetCursorPosition(const Vec2F& position)
    {
        CGPoint point = CGPointMake(position.x, position.y);
        CGWarpMouseCursorPosition(point);
    }

    String Application::GetBinPath() const
    {
        NSString* bundlePath = [[NSBundle mainBundle] bundlePath];
        return String([bundlePath UTF8String]) + "/";
    }
}

#endif // PLATFORM_MAC
