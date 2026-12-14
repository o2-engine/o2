#include "o2Editor/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Utils/Serialization/DataValue.h"
#include "o2Editor/Pipeline/Providers/VideoProviders.h"

using namespace o2;
using namespace Editor;

TEST(GeminiProvider, TheBackgroundIsAskedForOnlyWhereTheModelRendersIt)
{
    DataDocument native;
    GeminiProvider::BuildImageBody(native, "gemini-nano-banana-3", "a coin", {}, -1, true);
    auto imageConfig = native.FindMember("generationConfig")->FindMember("imageConfig");
    ASSERT_TRUE(imageConfig);
    EXPECT_EQ(String(imageConfig->FindMember("background")->GetString()), String("TRANSPARENT"));
    EXPECT_FALSE(imageConfig->FindMember("imageSize"));

    DataDocument opaque;
    GeminiProvider::BuildImageBody(opaque, "gemini-nano-banana-3", "a coin", {}, -1);
    EXPECT_FALSE(opaque.FindMember("generationConfig")->FindMember("imageConfig"));

    DataDocument older;
    GeminiProvider::BuildImageBody(older, "gemini-3.1-flash-image", "a coin", {}, -1, true);
    EXPECT_FALSE(older.FindMember("generationConfig")->FindMember("imageConfig"));
}

TEST(GeminiProvider, SpeechFrom38OnKeepsTheStyleOutOfTheTranscript)
{
    DataDocument body;
    GeminiProvider::BuildSpeechBody(body, "gemini-3.8-flash-tts", "Hello", "Kore", "cheerfully");
    auto& part = body["contents"][0]["parts"][0];
    EXPECT_EQ(String(part["text"].GetString()), String("Hello"));
    EXPECT_EQ(String(part["speech_metadata"]["style"].GetString()), String("cheerfully"));
    auto& voice = body["generationConfig"]["speechConfig"]["voiceConfig"];
    EXPECT_EQ(String(voice["voice"].GetString()), String("Kore"));
    EXPECT_FALSE(voice.FindMember("prebuiltVoiceConfig"));

    DataDocument plain;
    GeminiProvider::BuildSpeechBody(plain, "gemini-3.8-flash-lite-tts", "Hello", "Kore", "");
    EXPECT_FALSE(plain["contents"][0]["parts"][0].FindMember("speech_metadata"));

    DataDocument old;
    GeminiProvider::BuildSpeechBody(old, "gemini-2.5-flash-preview-tts", "Hello", "Kore", "cheerfully");
    EXPECT_EQ(String(old["contents"][0]["parts"][0]["text"].GetString()), String("cheerfully: Hello"));
    EXPECT_EQ(String(old["generationConfig"]["speechConfig"]["voiceConfig"]["prebuiltVoiceConfig"]["voiceName"].GetString()), String("Kore"));
}

TEST(OmniProvider, RequestFollowsWhatTheModelTakes)
{
    EXPECT_EQ(OmniProvider::SnapDuration(1), 3);
    EXPECT_EQ(OmniProvider::SnapDuration(10), 10);
    EXPECT_EQ(OmniProvider::SnapDuration(30), 15);
    EXPECT_EQ(OmniProvider::SnapDuration(0), 8);
    EXPECT_EQ(OmniProvider::SnapAspectRatio("1:1"), String("16:9"));
    EXPECT_EQ(OmniProvider::SnapAspectRatio("9:16"), String("9:16"));
    EXPECT_TRUE(OmniProvider::IsRetiredModel("veo-3.1-generate-preview"));
    EXPECT_FALSE(OmniProvider::IsRetiredModel(OmniProvider::defaultModel));

    VideoGenerateInput input;
    input.prompt = "the coin spins";
    input.references = { { "", "raw" } };
    DataDocument one;
    OmniProvider::BuildBody(one, input, OmniProvider::defaultModel, 4, "16:9");
    EXPECT_EQ(String(one["model"].GetString()), String("gemini-omni-1.2-flash"));
    ASSERT_EQ(one["input"].GetElementsCount(), 2);
    EXPECT_EQ(String(one["input"][0]["mime_type"].GetString()), String("image/png"));
    EXPECT_EQ(String(one["input"][1]["text"].GetString()), String("the coin spins"));
    EXPECT_EQ(String(one["response_format"]["duration"].GetString()), String("4s"));
    EXPECT_EQ(String(one["response_format"]["delivery"].GetString()), String("uri"));
    EXPECT_FALSE(one.FindMember("generation_config"));

    for (int i = 0; i < 7; i++)
        input.references.Add({ "image/jpeg", "jpg" });
    DataDocument many;
    OmniProvider::BuildBody(many, input, OmniProvider::defaultModel, 8, "9:16");
    EXPECT_EQ(many["input"].GetElementsCount(), 7) << "six references and the text";
    EXPECT_EQ(String(many["generation_config"]["video_config"]["task"].GetString()), String("reference_to_video"));
}
