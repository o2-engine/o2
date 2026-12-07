#ifdef PLATFORM_IOS
#import "SceneDelegate.h"
#import "AppDelegate.h"
#import "ApplicationPlatformWrapper.h"
#import "RendererView.h"

@implementation O2SceneDelegate

@synthesize window;

- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)connectionOptions
{
    if (![scene isKindOfClass:[UIWindowScene class]] || !o2::ApplicationPlatformWrapper::viewController)
        return;

    window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    [window setRootViewController:o2::ApplicationPlatformWrapper::viewController];
    [window makeKeyAndVisible];

    if (auto app = (AppDelegate *)UIApplication.sharedApplication.delegate)
        app.window = window;
}

@end

#endif
