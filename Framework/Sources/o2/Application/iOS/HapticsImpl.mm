#include "o2/stdafx.h"

#ifdef PLATFORM_IOS

#import <UIKit/UIKit.h>
#import <CoreHaptics/CoreHaptics.h>

#include "o2/Application/Haptics.h"

namespace o2
{
    namespace
    {
        CHHapticEngine* engine = nil;
        bool engineFailed = false;

        // The engine stops when the app goes to the background or the system resets it: started again on the next knock
        CHHapticEngine* Engine()
        {
            if (engine || engineFailed)
                return engine;

            if (!CHHapticEngine.capabilitiesForHardware.supportsHaptics)
            {
                engineFailed = true;
                return nil;
            }

            NSError* error = nil;
            engine = [[CHHapticEngine alloc] initAndReturnError:&error];
            if (!engine)
            {
                engineFailed = true;
                return nil;
            }

            engine.playsHapticsOnly = YES;
            engine.autoShutdownEnabled = YES;
            engine.resetHandler = ^{ [engine startAndReturnError:nil]; };
            [engine startAndReturnError:nil];
            return engine;
        }

        CHHapticEventParameter* Parameter(CHHapticEventParameterID id, float value)
        {
            return [[[CHHapticEventParameter alloc] initWithParameterID:id value:value] autorelease];
        }
    }

    namespace HapticsPlatform
    {
        bool IsSupported()
        {
            return CHHapticEngine.capabilitiesForHardware.supportsHaptics;
        }

        void Play(HapticFeedback feedback)
        {
            static UISelectionFeedbackGenerator* selection = [[UISelectionFeedbackGenerator alloc] init];
            static UINotificationFeedbackGenerator* notification = [[UINotificationFeedbackGenerator alloc] init];
            static UIImpactFeedbackGenerator* light = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
            static UIImpactFeedbackGenerator* medium = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleMedium];
            static UIImpactFeedbackGenerator* heavy = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleHeavy];

            switch (feedback)
            {
            case HapticFeedback::Selection: [selection selectionChanged]; break;
            case HapticFeedback::Light:     [light impactOccurred]; break;
            case HapticFeedback::Medium:    [medium impactOccurred]; break;
            case HapticFeedback::Heavy:     [heavy impactOccurred]; break;
            case HapticFeedback::Success:   [notification notificationOccurred:UINotificationFeedbackTypeSuccess]; break;
            case HapticFeedback::Warning:   [notification notificationOccurred:UINotificationFeedbackTypeWarning]; break;
            case HapticFeedback::Error:     [notification notificationOccurred:UINotificationFeedbackTypeError]; break;
            }
        }

        void Pulse(float intensity, float sharpness, float duration)
        {
            @autoreleasepool
            {
                CHHapticEngine* haptics = Engine();
                if (!haptics)
                {
                    static UIImpactFeedbackGenerator* heavy = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleHeavy];
                    [heavy impactOccurredWithIntensity:intensity];
                    return;
                }

                NSMutableArray<CHHapticEvent*>* events = [NSMutableArray array];
                NSArray<CHHapticEventParameter*>* knock = @[ Parameter(CHHapticEventParameterIDHapticIntensity, intensity),
                                                             Parameter(CHHapticEventParameterIDHapticSharpness, sharpness) ];
                [events addObject:[[[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticTransient parameters:knock
                                                               relativeTime:0.0] autorelease]];

                NSArray<CHHapticParameterCurve*>* curves = @[];
                if (duration > 0.02f)
                {
                    NSArray<CHHapticEventParameter*>* rumble = @[ Parameter(CHHapticEventParameterIDHapticIntensity, intensity*0.85f),
                                                                  Parameter(CHHapticEventParameterIDHapticSharpness, sharpness*0.5f) ];
                    [events addObject:[[[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticContinuous parameters:rumble
                                                                   relativeTime:0.0 duration:duration] autorelease]];

                    // The rumble dies away: full at once, a third at the middle, nothing at the end
                    NSArray<CHHapticParameterCurveControlPoint*>* points = @[
                        [[[CHHapticParameterCurveControlPoint alloc] initWithRelativeTime:0.0 value:1.0] autorelease],
                        [[[CHHapticParameterCurveControlPoint alloc] initWithRelativeTime:duration*0.5 value:0.35] autorelease],
                        [[[CHHapticParameterCurveControlPoint alloc] initWithRelativeTime:duration value:0.0] autorelease] ];
                    curves = @[ [[[CHHapticParameterCurve alloc] initWithParameterID:CHHapticDynamicParameterIDHapticIntensityControl
                                                                      controlPoints:points relativeTime:0.0] autorelease] ];
                }

                NSError* error = nil;
                CHHapticPattern* pattern = [[[CHHapticPattern alloc] initWithEvents:events parameterCurves:curves error:&error] autorelease];
                id<CHHapticPatternPlayer> player = pattern ? [haptics createPlayerWithPattern:pattern error:&error] : nil;
                if (!player)
                    return;

                if (![player startAtTime:CHHapticTimeImmediate error:&error])
                {
                    [haptics startAndReturnError:nil];
                    [player startAtTime:CHHapticTimeImmediate error:nil];
                }
            }
        }
    }
}

#endif
