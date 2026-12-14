#include "o2Editor/stdafx.h"
#include "VideoProviders.h"

#include "o2/Utils/System/Time/Time.h"
#include "o2Editor/Pipeline/PipelineUtils.h"

#include <ctime>

namespace Editor
{
    namespace OmniProvider
    {
        static const String baseUrl = "https://generativelanguage.googleapis.com/v1beta";
        static const float pollIntervalSeconds = 5.0f;
        static const float pollTimeoutSeconds = 600.0f;

        static Map<String, String> KeyHeaders(const String& apiKey)
        {
            Map<String, String> headers;
            headers["x-goog-api-key"] = apiKey;
            return headers;
        }

        bool IsRetiredModel(const String& model)
        {
            return model.ToLowerCase().StartsWith("veo-");
        }

        int SnapDuration(int requested)
        {
            return Math::Clamp(requested > 0 ? requested : 8, 3, 15);
        }

        String SnapAspectRatio(const String& requested)
        {
            return requested == "9:16" ? "9:16" : "16:9";
        }

        void BuildBody(DataDocument& body, const VideoGenerateInput& input, const String& model, int seconds, const String& aspect)
        {
            int count = Math::Min(maxReferences, input.references.Count());
            body.SetObject();
            body["model"] = model;
            auto& parts = body["input"];
            parts.SetArray();
            for (int i = 0; i < count; i++)
            {
                auto& ref = input.references[i];
                auto& image = parts.AddElement();
                image.SetObject();
                image["type"] = String("image");
                image["mime_type"] = ref.mimeType.IsEmpty() ? String("image/png") : ref.mimeType;
                image["data"] = PipelineUtils::Base64Encode(ref.data);
            }
            auto& text = parts.AddElement();
            text.SetObject();
            text["type"] = String("text");
            text["text"] = input.prompt;

            auto& format = body["response_format"];
            format.SetObject();
            format["type"] = String("video");
            format["aspect_ratio"] = aspect;
            format["duration"] = (String)seconds + "s";
            format["delivery"] = String("uri");

            // Two pictures without a task may be read as the first and the last frame
            if (count > 1)
            {
                auto& config = body["generation_config"];
                config.SetObject();
                auto& video = config["video_config"];
                video.SetObject();
                video["task"] = String("reference_to_video");
            }
        }

        // The clip of an answer: the video block of its model output; texts collects what the model said instead
        static const DataValue* FindClip(const DataValue& answer, String& texts)
        {
            auto steps = AiHttp::Member(&answer, "steps");
            if (!steps || !steps->IsArray())
                return nullptr;

            for (auto& step : *steps)
            {
                auto content = AiHttp::Member(&step, "content");
                if (AiHttp::StringOf(AiHttp::Member(&step, "type")) != "model_output" || !content || !content->IsArray())
                    continue;

                for (auto& block : *content)
                {
                    if (AiHttp::StringOf(AiHttp::Member(&block, "type")) == "video")
                        return &block;

                    texts += AiHttp::StringOf(AiHttp::Member(&block, "text"));
                }
            }
            return nullptr;
        }

        // The id in an address such as ".../files/abc123:download?alt=media"
        static String FileIdOf(const String& uri)
        {
            int at = uri.Find("files/");
            if (at < 0)
                return "";

            int end = at + 6;
            while (end < uri.Length() && (isalnum((unsigned char)uri[end]) || uri[end] == '-' || uri[end] == '_'))
                end++;
            return uri.SubStr(at + 6, end);
        }

        Coroutine<AiBytesResult> GenerateVideo(const Ref<PipelineExecContext>& ctx, const String& apiKey, const VideoGenerateInput& input)
        {
            AiBytesResult result;
            String model = input.model.IsEmpty() ? defaultModel : input.model;
            if (IsRetiredModel(model))
            {
                result.error = model + " no longer exists: Google shut Veo down in the Gemini API on 22 October 2026. Pick Gemini Omni 1.2 Flash (" +
                    defaultModel + ") or a Kling model in the node";
                co_return result;
            }
            if (apiKey.IsEmpty()) { result.error = "Gemini API key is not configured (Pipeline settings)"; co_return result; }
            if (input.prompt.Trimed(" \n\r\t").IsEmpty()) { result.error = "videoGen: the prompt is empty - connect a text input or type one in the node"; co_return result; }

            int seconds = SnapDuration(input.durationSeconds);
            if (seconds != input.durationSeconds && ctx)
                ctx->Log("omni: clips are 3 to 15 s long - " + (String)input.durationSeconds + "s -> " + (String)seconds + "s");

            String aspect = SnapAspectRatio(input.aspectRatio);
            if (aspect != input.aspectRatio && ctx)
                ctx->Log("omni: 16:9 or 9:16 only - " + input.aspectRatio + " -> " + aspect);

            if (input.references.Count() > maxReferences && ctx)
                ctx->Log("omni: only the first " + (String)maxReferences + " of " + (String)input.references.Count() + " references are sent");

            DataDocument body;
            BuildBody(body, input, model, seconds, aspect);

            auto request = AiHttp::MakeJsonPost(baseUrl + "/interactions", body, KeyHeaders(apiKey), 600.0f);
            AiHttpResult start = co_await AiHttp::Send(ctx, request, "Omni video");
            if (!start.ok) { result.error = AiHttp::DescribeError(start, "Omni video", model); co_return result; }

            DataDocument answer;
            answer = static_cast<const DataValue&>(start.json);
            String id = AiHttp::StringOf(AiHttp::Member(&answer, "id"));
            float waited = 0.0f;
            while (AiHttp::StringOf(AiHttp::Member(&answer, "status")) == "in_progress")
            {
                if (waited > pollTimeoutSeconds) { result.error = "Video generation timed out after 10 min (model " + model + ")"; co_return result; }
                if (ctx && ctx->IsCancelled()) { result.error = "Cancelled"; co_return result; }

                co_await WaitTime(pollIntervalSeconds);
                co_await SwitchToMain();
                waited += pollIntervalSeconds;

                auto poll = AiHttp::MakeGet(baseUrl + "/interactions/" + id, KeyHeaders(apiKey), 60.0f);
                AiHttpResult polled = co_await AiHttp::Send(ctx, poll, "Omni poll");
                if (!polled.ok) { result.error = AiHttp::DescribeError(polled, "Omni poll", model); co_return result; }
                answer = static_cast<const DataValue&>(polled.json);
            }

            String texts;
            auto clip = FindClip(answer, texts);
            String b64 = AiHttp::StringOf(AiHttp::Member(clip, "data"));
            String file = FileIdOf(AiHttp::StringOf(AiHttp::Member(clip, "uri")));
            if (b64.IsEmpty() && file.IsEmpty())
            {
                String said = AiHttp::StringOf(AiHttp::Member(AiHttp::Element(AiHttp::Member(&answer, "errors"), 0), "message"), texts);
                result.error = "Gemini Omni returned no video (model " + model + ", status " +
                    AiHttp::StringOf(AiHttp::Member(&answer, "status"), "unknown") + ")" +
                    (said.IsEmpty() ? String() : ": " + said.SubStr(0, Math::Min(300, said.Length())));
                co_return result;
            }

            if (!b64.IsEmpty())
                result.data = PipelineUtils::Base64Decode(b64);
            else
            {
                // The file is named before it can be downloaded
                String state;
                while (state != "ACTIVE")
                {
                    if (waited > pollTimeoutSeconds) { result.error = "Video generation timed out after 10 min (model " + model + ")"; co_return result; }
                    if (ctx && ctx->IsCancelled()) { result.error = "Cancelled"; co_return result; }

                    co_await WaitTime(pollIntervalSeconds);
                    co_await SwitchToMain();
                    waited += pollIntervalSeconds;

                    auto poll = AiHttp::MakeGet(baseUrl + "/files/" + file, KeyHeaders(apiKey), 60.0f);
                    AiHttpResult polled = co_await AiHttp::Send(ctx, poll, "Omni file");
                    if (!polled.ok) { result.error = AiHttp::DescribeError(polled, "Omni file", model); co_return result; }

                    state = AiHttp::StringOf(AiHttp::Member(&polled.json, "state"));
                    if (state == "FAILED")
                    {
                        result.error = "Video generation failed (model " + model + "): " +
                            AiHttp::StringOf(AiHttp::Member(AiHttp::Member(&polled.json, "error"), "message"), "no reason given");
                        co_return result;
                    }
                }

                auto download = AiHttp::MakeGet(baseUrl + "/files/" + file + ":download?alt=media", KeyHeaders(apiKey), 600.0f);
                AiHttpResult got = co_await AiHttp::Send(ctx, download, "Omni download", false);
                if (!got.ok) { result.error = "Video download failed: HTTP " + (String)got.status; co_return result; }
                result.data = got.body;
            }

            result.ok = true;
            result.mimeType = "video/mp4";
            result.seconds = seconds;
            co_return result;
        }
    }

    namespace KlingProvider
    {
        static const String baseUrl = "https://api-singapore.klingai.com";
        static const float pollIntervalSeconds = 5.0f;
        static const float pollTimeoutSeconds = 900.0f;

        const Vector<String> models = { "kling-v2-1-master", "kling-v2-1", "kling-v2-master", "kling-v1-6", "kling-v1-5", "kling-v1" };

        static String Base64Url(const String& data)
        {
            String s = PipelineUtils::Base64Encode(data);
            s.ReplaceAll("+", "-");
            s.ReplaceAll("/", "_");
            s.ReplaceAll("=", "");
            return s;
        }

        String MakeJwt(const String& accessKey, const String& secretKey)
        {
            time_t now = time(nullptr);
            String header = Base64Url("{\"alg\":\"HS256\",\"typ\":\"JWT\"}");
            String payload = Base64Url("{\"iss\":\"" + accessKey + "\",\"exp\":" + (String)(int)(now + 1800) + ",\"nbf\":" + (String)(int)(now - 5) + "}");
            String signature = Base64Url(PipelineUtils::HmacSha256(secretKey, header + "." + payload));
            return header + "." + payload + "." + signature;
        }

        String Bearer(const String& accessKey, const String& secretKey)
        {
            if (accessKey.StartsWith("api-key-") || secretKey.IsEmpty())
                return accessKey;

            return MakeJwt(accessKey, secretKey);
        }

        static Map<String, String> AuthHeaders(const String& accessKey, const String& secretKey)
        {
            Map<String, String> headers;
            headers["Authorization"] = "Bearer " + Bearer(accessKey, secretKey);
            return headers;
        }

        Coroutine<AiBytesResult> GenerateVideo(const Ref<PipelineExecContext>& ctx, const String& accessKey, const String& secretKey,
                                               const VideoGenerateInput& input)
        {
            AiBytesResult result;
            if (accessKey.IsEmpty()) { result.error = "Kling API key is not configured (Pipeline settings)"; co_return result; }

            String model = input.model.IsEmpty() ? models[0] : input.model;
            int refs = input.references.Count();
            String endpoint = refs == 0 ? "/v1/videos/text2video" : refs == 1 ? "/v1/videos/image2video" : "/v1/videos/multi-image2video";

            DataDocument body;
            body.SetObject();
            body["model_name"] = model;
            body["prompt"] = input.prompt;
            body["duration"] = String(input.durationSeconds >= 10 ? "10" : "5");
            body["aspect_ratio"] = input.aspectRatio;
            if (refs == 1)
                body["image"] = PipelineUtils::Base64Encode(input.references[0].data);
            else if (refs > 1)
            {
                auto& list = body["image_list"];
                list.SetArray();
                for (int i = 0; i < Math::Min(4, refs); i++)
                {
                    auto& item = list.AddElement();
                    item.SetObject();
                    item["image"] = PipelineUtils::Base64Encode(input.references[i].data);
                }
            }

            auto request = AiHttp::MakeJsonPost(baseUrl + endpoint, body, AuthHeaders(accessKey, secretKey), 120.0f);
            AiHttpResult start = co_await AiHttp::Send(ctx, request, "Kling start");
            if (!start.ok) { result.error = AiHttp::DescribeError(start, "Kling start", model); co_return result; }

            String taskId = AiHttp::StringOf(AiHttp::Member(AiHttp::Member(&start.json, "data"), "task_id"));
            if (taskId.IsEmpty()) { result.error = "Kling did not return a task id: " + AiHttp::StringOf(AiHttp::Member(&start.json, "message")); co_return result; }
            if (ctx) ctx->Log("kling: task " + taskId + " created");

            float waited = 0.0f;
            while (true)
            {
                if (waited > pollTimeoutSeconds) { result.error = "Kling generation timed out (model " + model + ")"; co_return result; }
                if (ctx && ctx->IsCancelled()) { result.error = "Cancelled"; co_return result; }

                co_await WaitTime(pollIntervalSeconds);
                co_await SwitchToMain();
                waited += pollIntervalSeconds;

                auto poll = AiHttp::MakeGet(baseUrl + endpoint + "/" + taskId, AuthHeaders(accessKey, secretKey), 60.0f);
                AiHttpResult polled = co_await AiHttp::Send(ctx, poll, "Kling poll");
                if (!polled.ok) { result.error = AiHttp::DescribeError(polled, "Kling poll", model); co_return result; }

                auto data = AiHttp::Member(&polled.json, "data");
                String status = AiHttp::StringOf(AiHttp::Member(data, "task_status"));
                if (status == "failed")
                {
                    result.error = "Kling generation failed: " + AiHttp::StringOf(AiHttp::Member(data, "task_status_msg"), "unknown error");
                    co_return result;
                }
                if (status != "succeed")
                    continue;

                auto video = AiHttp::Element(AiHttp::Member(AiHttp::Member(data, "task_result"), "videos"), 0);
                String url = AiHttp::StringOf(AiHttp::Member(video, "url"));
                if (url.IsEmpty()) { result.error = "Kling returned no video url"; co_return result; }

                auto download = AiHttp::MakeGet(url, {}, 600.0f);
                AiHttpResult got = co_await AiHttp::Send(ctx, download, "Kling download", false);
                if (!got.ok) { result.error = "Kling video download failed: HTTP " + (String)got.status; co_return result; }

                result.ok = true;
                result.data = got.body;
                result.mimeType = "video/mp4";
                result.seconds = (int)AiHttp::NumberOf(AiHttp::Member(video, "duration"), (float)input.durationSeconds);
                co_return result;
            }
        }
    }
}
