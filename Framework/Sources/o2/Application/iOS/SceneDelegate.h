#ifdef PLATFORM_IOS

#import <UIKit/UIKit.h>

// The window of a scene based app: iOS 27 stops apps built with its SDK that keep the window of the app delegate.
// Info.plist names this class in UIApplicationSceneManifest; without the manifest the app delegate makes the window
@interface O2SceneDelegate : UIResponder <UIWindowSceneDelegate>

@property (strong, nonatomic) UIWindow *window;

@end

#endif
