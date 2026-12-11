#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Application/Haptics.h"

using namespace o2;

namespace
{
    int Total(const HapticWave& wave)
    {
        int total = 0;
        for (int time : wave.timings)
            total += time;

        return total;
    }
}

TEST(Haptics, NamesAreTheStandardTaps)
{
    HapticFeedback feedback = HapticFeedback::Heavy;
    ASSERT_TRUE(ParseHapticFeedback("tap", feedback));
    EXPECT_EQ(feedback, HapticFeedback::Selection);

    ASSERT_TRUE(ParseHapticFeedback("selection", feedback));
    EXPECT_EQ(feedback, HapticFeedback::Selection);

    ASSERT_TRUE(ParseHapticFeedback("medium", feedback));
    EXPECT_EQ(feedback, HapticFeedback::Medium);

    ASSERT_TRUE(ParseHapticFeedback("error", feedback));
    EXPECT_EQ(feedback, HapticFeedback::Error);

    EXPECT_FALSE(ParseHapticFeedback("explosion", feedback));
    EXPECT_FALSE(Haptics::PlayNamed("explosion"));
    EXPECT_TRUE(Haptics::PlayNamed("light"));
}

TEST(Haptics, DesktopHasNone)
{
    EXPECT_FALSE(Haptics::IsSupported());
    Haptics::Play(HapticFeedback::Heavy);
    Haptics::Pulse(1.0f, 0.5f, 0.3f);
}

TEST(Haptics, PulseIsAKnockOfItsStrengthAndSharpness)
{
    auto soft = MakeHapticPulseWave(0.5f, 0.0f, 0.0f, true);
    ASSERT_EQ(soft.timings.Count(), 1);
    EXPECT_EQ(soft.timings[0], 30);
    EXPECT_EQ(soft.amplitudes[0], 128);

    auto sharp = MakeHapticPulseWave(1.0f, 1.0f, 0.0f, true);
    ASSERT_EQ(sharp.timings.Count(), 1);
    EXPECT_EQ(sharp.timings[0], 12);
    EXPECT_EQ(sharp.amplitudes[0], 255);

    EXPECT_TRUE(MakeHapticPulseWave(0.0f, 0.5f, 0.5f, true).timings.IsEmpty());
}

TEST(Haptics, PulseRumbleDiesAwayOverItsDuration)
{
    auto wave = MakeHapticPulseWave(1.0f, 0.5f, 0.4f, true);
    ASSERT_GT(wave.timings.Count(), 3);
    EXPECT_LE(Total(wave), 21 + 400);
    EXPECT_GE(Total(wave), 21 + 300);

    for (int i = 2; i < wave.amplitudes.Count(); i++)
        EXPECT_LE(wave.amplitudes[i], wave.amplitudes[i - 1]);

    EXPECT_LT(wave.amplitudes[1], wave.amplitudes[0]);
    EXPECT_GT(wave.amplitudes.Last(), 0);
}

TEST(Haptics, WithoutAmplitudeControlAMotorIsOnOrOff)
{
    auto wave = MakeHapticPulseWave(1.0f, 0.5f, 0.4f, false);
    for (int amplitude : wave.amplitudes)
        EXPECT_TRUE(amplitude == 0 || amplitude == 255);

    // Only the strong start of the rumble is kept, a weak knock is shorter
    EXPECT_LT(Total(wave), Total(MakeHapticPulseWave(1.0f, 0.5f, 0.4f, true)));
    EXPECT_LT(Total(MakeHapticPulseWave(0.2f, 0.5f, 0.0f, false)), Total(MakeHapticPulseWave(1.0f, 0.5f, 0.0f, false)));
}

TEST(Haptics, NotificationsAreKnocksWithPauses)
{
    auto success = MakeHapticFeedbackWave(HapticFeedback::Success, true);
    ASSERT_EQ(success.amplitudes.Count(), 3);
    EXPECT_EQ(success.amplitudes[1], 0);
    EXPECT_LT(success.amplitudes[0], success.amplitudes[2]);

    auto error = MakeHapticFeedbackWave(HapticFeedback::Error, true);
    ASSERT_EQ(error.amplitudes.Count(), 5);
    EXPECT_EQ(error.amplitudes[1], 0);
    EXPECT_EQ(error.amplitudes[3], 0);

    EXPECT_LT(MakeHapticFeedbackWave(HapticFeedback::Light, true).amplitudes[0],
              MakeHapticFeedbackWave(HapticFeedback::Heavy, true).amplitudes[0]);
}
