#pragma once

#include "o2Editor/Pipeline/Providers/GeminiProvider.h"

using namespace o2;

namespace Editor
{
    // Request of a video generation call
    struct VideoGenerateInput
    {
        String             prompt;               // Text prompt describing the clip
        String             model;                // Model id, provider default when empty
        Vector<AiImageRef> references;           // Reference images guiding the clip, provider limits apply
        String             aspectRatio = "16:9"; // Requested aspect ratio, snapped to what the model supports
        int                durationSeconds = 8;  // Requested clip length, snapped to what the model supports
    };

    // Google's video model, Gemini Omni, on the Interactions API: one request carries the prompt and the pictures, the answer
    // names the clip as a file. It replaced Veo, which Google took out of the Gemini API on 2026-10-22
    namespace OmniProvider
    {
        const String defaultModel = "gemini-omni-1.2-flash"; // Model used when the input names none
        const int    maxReferences = 6;                      // Reference images one request takes

        // True for a Veo model: none of them exists any more
        bool IsRetiredModel(const String& model);

        // Rounds the requested length to a whole number of seconds from 3 to 15
        int SnapDuration(int requested);

        // Returns 9:16 when requested, 16:9 otherwise
        String SnapAspectRatio(const String& requested);

        // Builds the body of the request that starts a clip
        void BuildBody(DataDocument& body, const VideoGenerateInput& input, const String& model, int seconds, const String& aspect);

        // Starts the generation, waits for the clip and downloads the mp4
        Coroutine<AiBytesResult> GenerateVideo(const Ref<PipelineExecContext>& ctx, const String& apiKey, const VideoGenerateInput& input);
    }

    // Kling (Kuaishou) task based API with JWT or API key auth
    namespace KlingProvider
    {
        extern const Vector<String> models; // Supported Kling model ids, the first one is the default

        // Builds an HS256 JWT from the access and secret keys, valid for 30 minutes
        String MakeJwt(const String& accessKey, const String& secretKey);

        // Returns the bearer token: the access key itself for "api-key-" keys, a fresh JWT otherwise
        String Bearer(const String& accessKey, const String& secretKey);

        // Creates the video task, polls it until it succeeds and downloads the mp4
        Coroutine<AiBytesResult> GenerateVideo(const Ref<PipelineExecContext>& ctx, const String& accessKey, const String& secretKey,
                                               const VideoGenerateInput& input);
    }
}
