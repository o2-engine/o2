#ifdef PLATFORM_IOS
#import "AppDelegate.h"
#import "SceneDelegate.h"
#import <MetalKit/MetalKit.h>
#import "ApplicationPlatformWrapper.h"
#import "RendererView.h"
#include "o2/Render/Render.h"
#include "o2/Render/Platforms/iOS/MetalWrappers.h"
#include "o2/Application/Application.h"
#include "o2/Utils/Debug/Debug.h"

@interface AppDelegate ()

@end

@implementation AppDelegate

@synthesize window;

- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)launchOptions {
    o2::ApplicationPlatformWrapper::viewController = [[RenderViewController alloc] init];
    
    auto view = [[RenderView alloc] init];
    o2::ApplicationPlatformWrapper::view = view;
    o2::ApplicationPlatformWrapper::viewController.view = view;
    
    view.device = MTLCreateSystemDefaultDevice();
    if(!view.device)
    {
        o2Debug.LogError("Metal is not supported on this device");
        return NO;
    }
    
    o2::ApplicationPlatformWrapper::renderer = [[RendererViewDelegate alloc] init];
    [o2::ApplicationPlatformWrapper::renderer mtkView:view drawableSizeWillChange:view.drawableSize];
    view.delegate = o2::ApplicationPlatformWrapper::renderer;
    
    o2::ApplicationPlatformWrapper::CallInitializePlatform();
    o2::ApplicationPlatformWrapper::LaunchApplication();

    // A scene based app gets its window from O2SceneDelegate when the scene connects. Only Info.plist names that class:
    // without this reference the linker drops it from the static library
    if ([[NSBundle mainBundle] objectForInfoDictionaryKey:@"UIApplicationSceneManifest"] && [O2SceneDelegate class])
        return YES;

    window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    [window setRootViewController:o2::ApplicationPlatformWrapper::viewController];
    [window makeKeyAndVisible];
    return YES;
}


- (void)applicationWillResignActive:(UIApplication *)application {
    // Sent when the application is about to move from active to inactive state. This can occur for certain types of temporary interruptions (such as an incoming phone call or SMS message) or when the user quits the application and it begins the transition to the background state.
    // Use this method to pause ongoing tasks, disable timers, and invalidate graphics rendering callbacks. Games should use this method to pause the game.
}


- (void)applicationDidEnterBackground:(UIApplication *)application {
    // Use this method to release shared resources, save user data, invalidate timers, and store enough application state information to restore your application to its current state in case it is terminated later.
}


- (void)applicationWillEnterForeground:(UIApplication *)application {
    // Called as part of the transition from the background to the active state; here you can undo many of the changes made on entering the background.
}


- (void)applicationDidBecomeActive:(UIApplication *)application {
    // Restart any tasks that were paused (or not yet started) while the application was inactive. If the application was previously in the background, optionally refresh the user interface.
}

@end

#endif
