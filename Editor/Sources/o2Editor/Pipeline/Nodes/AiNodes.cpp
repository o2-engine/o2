#include "o2Editor/stdafx.h"
#include "o2Editor/Pipeline/UiDoc/UiDocJs.h"
#include "o2Editor/Pipeline/Nodes/ImageExtractNode.h"
#include "o2Editor/Pipeline/Nodes/ImageToUiNode.h"
#include "o2Editor/Pipeline/Nodes/PipelineNodesCommon.h"
#include "o2Editor/Pipeline/PipelineEditRegion.h"
#include "o2Editor/Pipeline/PipelineUpscale.h"

#include "o2Editor/Pipeline/Providers/AiRouter.h"
#include "o2Editor/Pipeline/Providers/ElevenLabsProvider.h"

namespace Editor
{
    static PipelineRunResult ImageBytesResult(const AiBytesResult& r)
    {
        if (!r.ok)
            return PipelineRunResult::Fail(r.error);

        auto bitmap = DecodeImageBytes(r.data);
        if (!bitmap)
            return PipelineRunResult::Fail("provider returned an undecodable image (" + r.mimeType + ")");

        return PipelineRunResult::Single(PipelineValue::Image(bitmap));
    }

    // Free-form text generation through Gemini; extra text inputs are appended, images attached
    class AiTextNode : public PipelineNodeBase
    {
    public:
        AiTextNode()
        {
            mSchema.type = "aiText";
            mSchema.label = "AI text gen";
            mSchema.category = PipelineNodeCategory::AI;
            mSchema.description = "Generate text via Google Gemini. Takes a prompt input; extra text inputs are appended, images are sent to the model.";
            mSchema.inputs = { In("prompt", PipelinePortType::Text) };
            mSchema.outputs = { Out("out", PipelinePortType::Text) };
            mSchema.addableInputs = { PipelinePortType::Text, PipelinePortType::Image };
        }

        Coroutine<PipelineRunResult> Run(const Ref<PipelineExecContext>& ctx, const Map<String, PipelineValue>& inputs,
                                         const Ref<PipelineNode>& node) override
        {
            auto promptVal = Input(inputs, "prompt");
            if (!promptVal || !promptVal->IsText())
                co_return PipelineRunResult::Fail("aiText: input \"prompt\" is not connected");

            Vector<String> extraTexts;
            Vector<AiImageRef> images;
            for (auto& port : node->inputs)
            {
                if (port.name == "prompt") continue;
                auto v = InputOf(ctx, inputs, port);
                if (!v || !v->IsValid()) continue;
                if (v->IsText()) { if (!String(v->data).Trimed(" \n\r\t").IsEmpty()) extraTexts.Add(InputLabel(*node, port) + ":\n" + v->data); }
                else if (v->IsImage()) images.Add({ "image/png", v->GetPngBytes() });
            }

            String model = node->GetConfigString("model", GeminiProvider::defaultTextModel);
            String systemPrompt = node->GetConfigString("systemPrompt", "").Trimed(" \n\r\t");
            Vector<String> parts = { systemPrompt, promptVal->data };
            parts.Add(extraTexts);
            String prompt = JoinNonEmpty(parts, "\n\n");

            ctx->Log("aiText: model=" + model + " promptChars=" + (String)prompt.Length() + " images=" + (String)images.Count());
            AiTextResult r = co_await AiRouter::GenerateText(ctx, model, prompt, images);
            if (!r.ok) co_return PipelineRunResult::Fail(r.error);
            co_return PipelineRunResult::Single(PipelineValue::Text(r.text));
        }
    };

    // One described edit applied to a text through Gemini, the rest stays untouched
    class TextEditNode : public PipelineNodeBase
    {
    public:
        TextEditNode()
        {
            mSchema.type = "textEdit";
            mSchema.label = "AI text edit";
            mSchema.category = PipelineNodeCategory::AI;
            mSchema.description = "Apply a single described edit to the input text via Gemini, leaving everything else unchanged.";
            mSchema.inputs = { In("text", PipelinePortType::Text) };
            mSchema.outputs = { Out("out", PipelinePortType::Text) };
        }

        Coroutine<PipelineRunResult> Run(const Ref<PipelineExecContext>& ctx, const Map<String, PipelineValue>& inputs,
                                         const Ref<PipelineNode>& node) override
        {
            auto textVal = Input(inputs, "text");
            if (!textVal || !textVal->IsText())
                co_return PipelineRunResult::Fail("textEdit: input \"text\" is not connected");

            String instruction = node->GetConfigString("instruction", "").Trimed(" \n\r\t");
            if (instruction.IsEmpty())
                co_return PipelineRunResult::Fail("textEdit: no edit instruction provided");

            static const String systemPrompt =
                "You are a precise text-editing tool. You are given an ORIGINAL TEXT and an EDIT INSTRUCTION. "
                "Apply ONLY the specific change requested in the instruction. "
                "Leave everything else exactly as in the original - do not rephrase, reformat, fix typos, correct grammar, "
                "restructure, summarize, add, or remove anything that the instruction does not explicitly require. "
                "Preserve the original language of the text. Make the requested change directly and decisively. "
                "Output only the resulting edited text - no explanations, notes, preamble, or surrounding quotes.";

            String model = node->GetConfigString("model", GeminiProvider::defaultTextModel);
            String prompt = systemPrompt + "\n\nEDIT INSTRUCTION:\n" + instruction + "\n\nORIGINAL TEXT:\n" + textVal->data;
            ctx->Log("textEdit: model=" + model + " chars=" + (String)textVal->data.Length());
            AiTextResult r = co_await AiRouter::GenerateText(ctx, model, prompt, {});
            if (!r.ok) co_return PipelineRunResult::Fail(r.error);
            co_return PipelineRunResult::Single(PipelineValue::Text(r.text));
        }
    };

    // Expands a short description into a prompt written for the target model kind
    class PromptGenNode : public PipelineNodeBase
    {
    public:
        PromptGenNode()
        {
            mSchema.type = "promptGen";
            mSchema.label = "AI prompt gen";
            mSchema.category = PipelineNodeCategory::AI;
            mSchema.description = "Expand a short description into a prompt written for the chosen target: image, video, text, sound effect, music, or a spoken line.";
            mSchema.inputs = { In("description", PipelinePortType::Text) };
            mSchema.outputs = { Out("out", PipelinePortType::Text) };
            mSchema.addableInputs = { PipelinePortType::Text, PipelinePortType::Image };
        }

        static int MaxCharsFor(const String& target)
        {
            if (target == "sfx") return ElevenLabsProvider::sfxMaxPromptChars;
            if (target == "music") return 1200;
            if (target == "speech") return 300;
            return 0;
        }

        static String BuildSystemPrompt(const String& target, int maxChars)
        {
            Vector<String> common = {
                "You are a prompt engineer. You receive a short, simple DESCRIPTION and must turn it into one polished, ready-to-use prompt.",
                "Faithfully expand the description into a richer, clearer, well-structured prompt - elaborate ONLY on what the description implies; never add unrelated subjects, never change its intent, never ask questions.",
                "You may also receive ADDITIONAL REFERENCE text and/or images; use them to inform, enrich, and ground the prompt, while keeping the DESCRIPTION as the primary intent.",
            };
            if (target != "speech")
                common.Add("Always write the prompt in ENGLISH, even when the description is in another language.");
            common.Add("Output ONLY the prompt itself: no explanations, no preamble, no commentary, no labels, no surrounding quotes, no markdown, no trailing notes.");
            if (maxChars > 0)
                common.Add("HARD LIMIT: the prompt MUST be at most " + (String)maxChars + " characters, including spaces. Count as you write and stay comfortably under it. A longer prompt is unusable and will be cut off.");

            Vector<String> specific;
            if (target == "sfx")
            {
                specific = {
                    "The prompt targets a TEXT-TO-SOUND-EFFECT model (ElevenLabs). Aim for 10-60 words - this model works best with a short, concrete description, NOT a cinematic paragraph.",
                    "Name the sound source concretely: material, size, force, distance and the acoustic space (e.g. \"small room\", \"wide open field\", \"tiled bathroom reverb\").",
                    "Describe how the sound evolves in time when it matters (e.g. \"sharp attack, short decay\", \"starts quiet and swells into a crash\").",
                    "Use sound-design vocabulary where it fits: impact, whoosh, thud, click, rustle, crackle, ambience, drone, one-shot, riser, braam, glitch. Onomatopoeia alongside the description helps.",
                    "If the description implies a CONTINUOUS background (rain, wind, engine hum, crowd, machinery), write it as a steady seamless ambience with no distinct beginning or end.",
                    "If it implies a single EVENT (hit, jump, coin pickup, door, UI click), write it as a clean isolated one-shot with silence around it.",
                    "Add a production-quality cue such as \"high-quality, dry, close-miked game sound effect, no music, no speech\" when it does not crowd out the description.",
                    "Never include dialogue, song lyrics, or musical melody in a sound-effect prompt." };
            }
            else if (target == "music")
            {
                specific = {
                    "The prompt targets a MUSIC-generation model (Google Lyria 3). Describe the track, not a scene.",
                    "Cover, in this order where they apply: genre or blend of genres, the specific instruments, tempo in BPM, musical key or scale, mood adjectives, and how the piece develops.",
                    "For game background music, state that it is instrumental with no vocals and no lyrics, that it sits under gameplay without demanding attention, and that it should loop cleanly.",
                    "You may use structure tags such as [Intro], [Verse], [Chorus], [Bridge], [Outro] when the description implies sections.",
                    "NEVER name a real artist, band, song title, or record label, and never quote existing lyrics - the model blocks such prompts." };
            }
            else if (target == "speech")
            {
                specific = {
                    "The prompt targets a TEXT-TO-SPEECH model, so what you write is NOT a description of speech - it is the exact LINE OF DIALOGUE that will be spoken aloud.",
                    "Write only the words to be voiced, in natural spoken language, punctuated for delivery (commas and full stops set the pacing).",
                    "Do NOT include stage directions, emotion labels, speaker names, asterisks, brackets, or any description of the voice - those belong in the node's separate delivery field, not in the spoken text.",
                    "Keep it to what a character would actually say in the moment the description implies - usually one or two short sentences, as game dialogue and combat barks must be brief.",
                    "Write it in the language the DESCRIPTION asks to be spoken; when no language is specified, use English." };
            }
            else if (target == "text")
            {
                specific = { "The prompt targets a TEXT-generation model. Make it a precise, self-contained instruction that fully specifies the task, the desired output, tone, format, and any constraints implied by the description." };
            }
            else if (target == "video")
            {
                specific = {
                    "The prompt targets a VIDEO-generation model (such as Gemini Omni or Kling). Vividly describe the subject and scene, then the ACTION and MOTION over the course of the clip - what happens from the first frame to the last.",
                    "Specify camera work (angle and movement, e.g. static shot, slow pan, tracking, dolly-in), the art style or medium, lighting, color palette, mood, and pacing.",
                    "Keep it one flowing descriptive prompt (not a list) - concise but rich, suited to a short clip of a few seconds." };
            }
            else
            {
                specific = {
                    "The prompt targets an IMAGE-generation model. Vividly describe the subject and its key attributes, plus the art style or medium, composition and framing, lighting, color palette, mood, and level of detail.",
                    "Keep it a flowing descriptive prompt (not a list of questions) - concise but rich." };
            }

            common.Add(specific);
            return JoinNonEmpty(common, " ");
        }

        Coroutine<PipelineRunResult> Run(const Ref<PipelineExecContext>& ctx, const Map<String, PipelineValue>& inputs,
                                         const Ref<PipelineNode>& node) override
        {
            auto descVal = Input(inputs, "description");
            if (!descVal || !descVal->IsText())
                co_return PipelineRunResult::Fail("promptGen: input \"description\" is not connected");

            String description = String(descVal->data).Trimed(" \n\r\t");
            if (description.IsEmpty())
                co_return PipelineRunResult::Fail("promptGen: description is empty");

            Vector<String> extraTexts;
            Vector<AiImageRef> images;
            for (auto& port : node->inputs)
            {
                if (port.name == "description") continue;
                auto v = InputOf(ctx, inputs, port);
                if (!v || !v->IsValid()) continue;
                if (v->IsText()) { if (!String(v->data).Trimed(" \n\r\t").IsEmpty()) extraTexts.Add(InputLabel(*node, port) + ":\n" + v->data); }
                else if (v->IsImage()) images.Add({ "image/png", v->GetPngBytes() });
            }

            String model = node->GetConfigString("model", GeminiProvider::defaultTextModel);
            String target = node->GetConfigString("target", "image");
            static const Vector<String> targets = { "image", "video", "text", "sfx", "music", "speech" };
            if (!targets.Contains(target)) target = "image";

            String overrideRaw = node->GetConfigString("maxChars", "").Trimed();
            int maxChars = MaxCharsFor(target);
            if (!overrideRaw.IsEmpty())
            {
                int o = (int)PipelineUtils::ValueToNumber(*node->GetConfigValue("maxChars"), 0);
                if (o > 0) maxChars = o;
            }
            if (target == "sfx" && (maxChars <= 0 || maxChars > ElevenLabsProvider::sfxMaxPromptChars))
            {
                if (maxChars > ElevenLabsProvider::sfxMaxPromptChars)
                    ctx->Log("promptGen: max characters capped at " + (String)ElevenLabsProvider::sfxMaxPromptChars + " (ElevenLabs hard limit)");
                maxChars = ElevenLabsProvider::sfxMaxPromptChars;
            }

            Vector<String> parts = { BuildSystemPrompt(target, maxChars) };
            String custom = node->GetConfigString("systemPrompt", "").Trimed(" \n\r\t");
            if (!custom.IsEmpty())
                parts.Add("ADDITIONAL INSTRUCTIONS (follow them as long as they do not conflict with the rules above):\n" + custom);
            parts.Add("DESCRIPTION:\n" + description);
            if (!extraTexts.IsEmpty()) parts.Add("ADDITIONAL REFERENCE TEXT:\n" + JoinNonEmpty(extraTexts, "\n\n"));
            if (!images.IsEmpty()) parts.Add("ADDITIONAL REFERENCE IMAGES are attached - use them to inform the prompt.");
            String prompt = JoinNonEmpty(parts, "\n\n");

            ctx->Log("promptGen: model=" + model + " target=" + target + " chars=" + (String)description.Length() +
                     (maxChars ? " budget=" + (String)maxChars : String()));
            AiTextResult r = co_await AiRouter::GenerateText(ctx, model, prompt, images);
            if (!r.ok) co_return PipelineRunResult::Fail(r.error);

            String result = String(r.text).Trimed(" \n\r\t");
            if (maxChars > 0 && result.Length() > maxChars)
            {
                String trimmed = PipelineUtils::ClampPromptChars(result, maxChars);
                ctx->Log("promptGen: model returned " + (String)result.Length() + " chars over the " + (String)maxChars + " budget - trimmed to " + (String)trimmed.Length());
                result = trimmed;
            }
            co_return PipelineRunResult::Single(PipelineValue::Text(result));
        }
    };

    // Common transparent-render flow of the image nodes: the model's own alpha, chroma raw render, or white/black matte
    static Coroutine<PipelineRunResult> GenerateWithTransparency(const Ref<PipelineExecContext>& ctx, const PipelineNode& node,
                                                                 const String& model, const String& prompt,
                                                                 const Vector<AiImageRef>& references, const String& chromaSuffixPrompt,
                                                                 const String& whitePrompt, const String& nativePrompt)
    {
        bool transparent = node.GetConfigBool("transparentBg", false);
        auto tr = PipelineTransparency::Read(node);

        if (PipelineTransparency::UsesNativeTransparency(node))
        {
            AiBytesResult png = co_await AiRouter::GenerateImage(ctx, model, nativePrompt, references, ctx->seed, true);
            co_return ImageBytesResult(png);
        }

        if (transparent && tr.mode == "chroma")
        {
            AiBytesResult raw = co_await AiRouter::GenerateImage(ctx, model, chromaSuffixPrompt, references, ctx->seed);
            co_return ImageBytesResult(raw);
        }

        if (transparent)
        {
            AiBytesResult white = co_await AiRouter::GenerateImage(ctx, model, whitePrompt, references, ctx->seed);
            if (!white.ok) co_return PipelineRunResult::Fail(white.error);
            AiBytesResult black = co_await AiRouter::GenerateImage(ctx, model, PipelineTransparency::blackBgInstruction,
                                                                         { { "image/png", white.data } }, ctx->seed);
            if (!black.ok) co_return PipelineRunResult::Fail(black.error);

            auto w = DecodeImageBytes(white.data);
            auto b = DecodeImageBytes(black.data);
            if (!w || !b) co_return PipelineRunResult::Fail("provider returned undecodable images");
            co_return PipelineRunResult::Single(PipelineValue::Image(PipelineTransparency::MatteFromPair(*w, *b)));
        }

        AiBytesResult png = co_await AiRouter::GenerateImage(ctx, model, prompt, references, ctx->seed);
        co_return ImageBytesResult(png);
    }

    // Image generation through the Gemini image models, with the optional transparent background flow
    class NanoBananaGenNode : public PipelineNodeBase
    {
    public:
        NanoBananaGenNode()
        {
            mSchema.type = "nanoBananaGen";
            mSchema.label = "AI image gen";
            mSchema.category = PipelineNodeCategory::AI;
            mSchema.description = "Generate an image via Google Gemini image model. Prompt and reference are optional; add any number of extra reference image inputs.";
            mSchema.inputs = { In("prompt", PipelinePortType::Text), In("reference", PipelinePortType::Image) };
            mSchema.outputs = { Out("out", PipelinePortType::Image) };
            mSchema.addableInputs = { PipelinePortType::Image };
        }

        // A new node keeps its model in its config, as AssetsLine's editors do: a later change of the default never switches it
        void InitNode(const Ref<PipelineNode>& node) const override
        {
            node->SetConfigString("model", GeminiProvider::newNodeImageModel);
        }

        Coroutine<PipelineRunResult> Run(const Ref<PipelineExecContext>& ctx, const Map<String, PipelineValue>& inputs,
                                         const Ref<PipelineNode>& node) override
        {
            auto promptVal = Input(inputs, "prompt");
            auto references = ImageInputs(ctx, inputs, *node);
            String model = node->GetConfigString("model", GeminiProvider::defaultImageModel);
            String basePrompt = promptVal && promptVal->IsText() ? promptVal->data : String();
            String prompt = JoinNonEmpty({ basePrompt, node->GetConfigString("extraPrompt", "") }, "\n");
            auto tr = PipelineTransparency::Read(*node);
            bool transparent = node->GetConfigBool("transparentBg", false);

            ctx->Log("nanoBananaGen: model=" + model + " promptChars=" + (String)prompt.Length() + " refs=" + (String)references.Count() +
                     " transparent=" + (transparent ? "true" : "false") + (transparent ? " mode=" + tr.mode : String()));

            PipelineRunResult r = co_await GenerateWithTransparency(ctx, *node, model, prompt, references,
                JoinNonEmpty({ PipelineTransparency::ChromaBgInstruction(tr), prompt }, "\n\n"),
                JoinNonEmpty({ PipelineTransparency::whiteBgInstruction, prompt }, "\n\n"), prompt);
            co_return r;
        }
    };

    // Prompted image edit through Gemini; a drawn overlay marks where and what to change
    class ImageEditNode : public PipelineNodeBase
    {
    public:
        ImageEditNode()
        {
            mSchema.type = "imageEdit";
            mSchema.label = "AI image edit";
            mSchema.category = PipelineNodeCategory::AI;
            mSchema.description = "Edit the input image via Gemini using a text prompt and an optional hand-drawn overlay marking the change. The prompt can come from the prompt input; the node's own field adds to it. Add picture inputs for references the edit may use (an object, a character, a style to bring in); name them to point at them in the prompt.";
            // The edit prompt from another node (AssetsLine's input since 2026-11-11); the node's own field is added after it
            mSchema.inputs = { In("image", PipelinePortType::Image), In("prompt", PipelinePortType::Text) };
            mSchema.outputs = { Out("out", PipelinePortType::Image) };
            // Reference pictures for the edit (see ReferencePorts)
            mSchema.addableInputs = { PipelinePortType::Image };
        }

        // A new node keeps its model in its config, as AssetsLine's editors do: a later change of the default never switches it
        void InitNode(const Ref<PipelineNode>& node) const override
        {
            node->SetConfigString("model", GeminiProvider::newNodeImageModel);
        }

        // The picture being edited: the node's own image input (not one added by hand, whatever its name)
        static const PipelinePort* MainImagePort(const PipelineNode& node)
        {
            if (auto p = node.inputs.Find([](const PipelinePort& p) { return p.portType == PipelinePortType::Image && !p.custom && p.name == "image"; }))
                return p;
            return node.inputs.Find([](const PipelinePort& p) { return p.portType == PipelinePortType::Image && !p.custom; });
        }

        // Picture inputs added to the node: references the edit may use, each named for the model by its port name, else
        // "reference N"
        static Vector<Pair<const PipelinePort*, String>> ReferencePorts(const PipelineNode& node)
        {
            Vector<Pair<const PipelinePort*, String>> out;
            const PipelinePort* main = MainImagePort(node);
            Vector<Pair<String, int>> seen;
            for (auto& p : node.inputs)
            {
                if (p.portType != PipelinePortType::Image || &p == main || out.Count() >= MAX_REFERENCES)
                    continue;
                // The label is quoted in the instructions: no double quotes in it, and two inputs of one name told apart
                String base = UiDoc::JsTrim(UiDoc::ReplaceSpaceRuns(p.name.ReplacedAll("\"", "'"), " "));
                if (base.IsEmpty())
                    base = "reference " + (String)(out.Count() + 1);
                String key = UiDoc::JsToLower(base);
                int at = seen.IndexOf([&](const Pair<String, int>& x) { return x.first == key; });
                int n = at >= 0 ? ++seen[at].second : 1;
                if (at < 0)
                    seen.Add(Pair<String, int>(key, 1));
                out.Add(Pair<const PipelinePort*, String>(&p, n > 1 ? base + " (" + (String)n + ")" : base));
            }
            return out;
        }

        // At most this many reference pictures go with an edit
        static constexpr int MAX_REFERENCES = 12;

    public:
        // The instructions with the pictures listed in the order they are sent: the original, the drawing over it, then the
        // references. Without references they are the instructions as they always were
        static String EditInstructions(const String& system, bool overlay, const Vector<String>& refs)
        {
            if (refs.IsEmpty())
                return system;
            int first = overlay ? 3 : 2;
            Vector<String> list;
            for (int i = 0; i < refs.Count(); i++)
                list.Add("image " + (String)(first + i) + " is \"" + refs[i] + "\"");
            String joined;
            for (int i = 0; i < list.Count(); i++)
                joined += (i ? ", " : "") + list[i];
            return system + " After " + (overlay ? "those two images" : "the original") + " come " + (String)refs.Count() +
                " REFERENCE image(s) the user supplied: " + joined + ". They are not to be edited and are not the output: use them "
                "only as the instruction asks \xE2\x80\x94 an object, a character, a pattern, a style or a texture to bring into the "
                "original, matched closely; when the instruction names one, it means that image. The result is still the ORIGINAL "
                "image with the requested change, at its own framing, resolution and aspect ratio.";
        }

        // The edit prompt: the text on the prompt input, then the node's own field (either may be empty)
        static String EditPrompt(const PipelineValue* input, const String& own)
        {
            String fromInput = input && input->IsText() ? String(input->data).Trimed(" \n\r\t") : String();
            String mine = own.Trimed(" \n\r\t");
            if (fromInput.IsEmpty())
                return mine;

            return mine.IsEmpty() ? fromInput : fromInput + "\n\n" + mine;
        }

        Coroutine<PipelineRunResult> Run(const Ref<PipelineExecContext>& ctx, const Map<String, PipelineValue>& inputs,
                                         const Ref<PipelineNode>& node) override
        {
            static const String systemPrompt =
                "You are a precise image-editing tool. You are given an ORIGINAL image and an instruction describing a change. "
                "Apply ONLY the requested change. Keep everything else in the image exactly as in the original - "
                "do not alter the composition, framing, style, colors, lighting, or any region the instruction does not mention. "
                "If a SECOND image is provided, it is the original with a hand-drawn overlay marking where and what to change; "
                "use that drawing only as guidance for the location and intent of the edit, and produce a clean result without the drawn marks. "
                "Preserve the resolution and aspect ratio of the original. Make the change directly and decisively. "
                "Output only the edited image.";
            static const String whiteBgSystem =
                "Then isolate the main subject of the edited result and place it on a solid, uniform, pure white (#FFFFFF) background "
                "that fills the whole frame, removing the original background entirely. Keep the subject fully opaque with crisp edges. "
                "Do not add shadows, gradients, reflections, or vignettes.";

            auto valueOf = [&](const PipelinePort& port) -> const PipelineValue* {
                auto byId = ctx->inputsById.find(port.id);
                if (byId != ctx->inputsById.end())
                    return &byId->second;
                return ctx->inputsById.empty() ? Input(inputs, port.name) : nullptr;
            };
            const PipelinePort* mainPort = MainImagePort(*node);
            auto imageVal = mainPort ? valueOf(*mainPort) : Input(inputs, "image");
            if (!imageVal || !imageVal->IsImage()) co_return PipelineRunResult::Fail("imageEdit: input \"image\" is not connected");
            String prompt = EditPrompt(Input(inputs, "prompt"), node->GetConfigString("prompt", ""));
            if (prompt.IsEmpty()) co_return PipelineRunResult::Fail("imageEdit: no edit prompt - connect a text to the \"prompt\" input or type it on the node");

            String model = node->GetConfigString("model", GeminiProvider::defaultImageModel);
            auto base = imageVal->GetBitmap();
            Ref<Bitmap> overlaid;
            if (auto drawing = DecodeImageBytes(PipelineUtils::DataUrlToBytes(node->GetConfigString("drawing", ""))))
            {
                if (base && PipelineImageOps::HasContent(*drawing))
                    overlaid = PipelineImageOps::CompositeOverlay(*base, *drawing);
            }

            // The pictures added as inputs: references for the edit, after the original (and its drawing). Never cropped to a
            // frame - they are other pictures. An input with nothing connected is skipped
            Vector<AiImageRef> extra;
            Vector<String> labels;
            for (auto& ref : ReferencePorts(*node))
            {
                auto v = valueOf(*ref.first);
                if (!v || !v->IsImage())
                    continue;
                extra.Add({ "image/png", v->GetPngBytes() });
                labels.Add(ref.second);
            }
            String instructions = EditInstructions(systemPrompt, overlaid != nullptr, labels);
            String more = extra.IsEmpty() ? String() : " +" + (String)extra.Count() + " reference(s)";

            // A frame: the model edits a crop around it, pasted back; the rest of the image, background included, is kept
            PipelineImageOps::CropRect region;
            if (base && PipelineEditRegion::Of(*node, region))
            {
                auto boxes = PipelineEditRegion::PixelBoxes(base->GetSize(), region);
                auto& box = boxes.box;
                Vector<AiImageRef> cropped;
                for (auto& image : { base, overlaid })
                {
                    if (image)
                        cropped.Add({ "image/png", EncodeBitmapPng(*PipelineImageOps::CropPixels(*image, box.left, box.top, box.Width(), box.Height())) });
                }

                auto& r = boxes.region;
                ctx->Log("imageEdit: model=" + model + " frame=" + (String)r.left + "," + (String)r.top + "-" + (String)r.right + "," +
                         (String)r.bottom + " box=" + (String)box.left + "," + (String)box.top + "-" + (String)box.right + "," +
                         (String)box.bottom + " refs=" + (String)cropped.Count() + more);
                cropped.Add(extra);
                AiBytesResult edited = co_await AiRouter::GenerateImage(ctx, model,
                    instructions + "\n\n" + prompt + "\n\n" + PipelineEditRegion::promptSuffix, cropped, ctx->seed);
                if (!edited.ok)
                    co_return PipelineRunResult::Fail(edited.error);

                auto patch = DecodeImageBytes(edited.data);
                if (!patch)
                    co_return PipelineRunResult::Fail("provider returned an undecodable image (" + edited.mimeType + ")");

                co_return PipelineRunResult::Single(PipelineValue::Image(PipelineEditRegion::PasteRegionEdit(*base, *patch, boxes)));
            }

            Vector<AiImageRef> references = { { "image/png", imageVal->GetPngBytes() } };
            if (overlaid)
                references.Add({ "image/png", EncodeBitmapPng(*overlaid) });

            auto tr = PipelineTransparency::Read(*node);
            ctx->Log("imageEdit: model=" + model + " refs=" + (String)references.Count() + more + " promptChars=" + (String)prompt.Length());
            references.Add(extra);

            PipelineRunResult r = co_await GenerateWithTransparency(ctx, *node, model, instructions + "\n\n" + prompt, references,
                instructions + "\n\n" + prompt + "\n\nThen isolate the main subject of the edited result and remove the original background entirely. " + PipelineTransparency::ChromaBgInstruction(tr),
                instructions + "\n\n" + prompt + "\n\n" + whiteBgSystem,
                instructions + "\n\n" + prompt + "\n\n" + PipelineTransparency::nativeEditSuffix);
            co_return r;
        }
    };

    // Background removal by the image model: the subject stays exactly as it is, everything
    // around it is painted over with a flat backdrop, which is then keyed out or matted away
    // AI upscale: the image model redraws the input at a higher resolution with more detail, in one generation. The input is
    // padded with its edge pixels to the nearest frame the model renders, Gemini 3 image models are asked for the resolution
    // that covers the target, the padding is cut off the answer and it is resampled to the exact size. Models answer opaque:
    // a transparent input keeps its own shape, its alpha scaled to the target
    class AiUpscaleNode : public PipelineNodeBase
    {
    public:
        AiUpscaleNode()
        {
            mSchema.type = "aiUpscale";
            mSchema.label = "AI upscale";
            mSchema.category = PipelineNodeCategory::AI;
            mSchema.description = "Enlarge an image with the image model: it is redrawn at the new size with added detail; a prompt says which details and how.";
            mSchema.inputs = { In("image", PipelinePortType::Image) };
            mSchema.outputs = { Out("out", PipelinePortType::Image) };
        }

        // A new node keeps its model in its config, as AssetsLine's editors do: a later change of the default never switches it
        void InitNode(const Ref<PipelineNode>& node) const override
        {
            node->SetConfigString("model", GeminiProvider::newNodeImageModel);
        }

        // The input on a flat gray when it is transparent, centred in the padded size, the edge pixels repeated outwards
        static Ref<Bitmap> Pad(const Bitmap& source, const Vec2I& padded, const Vec2I& offset, bool flatten)
        {
            Vec2I size = source.GetSize();
            auto out = mmake<Bitmap>(PixelFormat::R8G8B8A8, padded);
            for (int y = 0; y < padded.y; y++)
            {
                int sy = Math::Clamp(y - offset.y, 0, size.y - 1);
                for (int x = 0; x < padded.x; x++)
                {
                    int sx = Math::Clamp(x - offset.x, 0, size.x - 1);
                    const UInt8* p = PipelineImageOps::Pixel(source, sx, sy);
                    UInt8* d = PipelineImageOps::Pixel(*out, x, y);
                    float a = flatten ? p[3]/255.0f : 1.0f;
                    for (int c = 0; c < 3; c++)
                        d[c] = (UInt8)Math::Clamp((int)std::lround(p[c]*a + 128.0f*(1.0f - a)), 0, 255);
                    d[3] = 255;
                }
            }
            return out;
        }

        Coroutine<PipelineRunResult> Run(const Ref<PipelineExecContext>& ctx, const Map<String, PipelineValue>& inputs,
                                         const Ref<PipelineNode>& node) override
        {
            auto imageVal = Input(inputs, "image");
            if (!imageVal || !imageVal->IsImage()) co_return PipelineRunResult::Fail("aiUpscale: input \"image\" is not connected");

            auto source = EnsureRgba(imageVal->GetBitmap());
            if (!source) co_return PipelineRunResult::Fail("aiUpscale: input is not a decodable image");

            String model = node->GetConfigString("model", GeminiProvider::defaultImageModel);
            String details = node->GetConfigString("prompt", "").Trimed(" \n\r\t");
            Vec2I in = source->GetSize();
            Vec2I target = PipelineUpscale::Target(*node, in);

            bool transparent = false;
            for (int y = 0; y < in.y && !transparent; y++)
            {
                for (int x = 0; x < in.x; x++)
                {
                    if (PipelineImageOps::Pixel(*source, x, y)[3] < 255) { transparent = true; break; }
                }
            }

            // 1. Pad to the frame the model renders
            auto frame = PipelineUpscale::ClosestAspect((float)in.x, (float)in.y);
            Vec2I padded = in;
            if ((float)in.x/in.y < frame.ratio)
                padded.x = (int)std::lround(in.y*frame.ratio);
            else
                padded.y = (int)std::lround(in.x/frame.ratio);
            Vec2I offset((padded.x - in.x)/2, (padded.y - in.y)/2);
            auto paddedImage = Pad(*source, padded, offset, transparent);

            // 2. One generation at the resolution that covers the target
            float longSide = Math::Max((float)target.x*padded.x/in.x, (float)target.y*padded.y/in.y);
            AiImageOptions options;
            options.renderSize = PipelineUpscale::RenderSizeFor(longSide);
            options.aspectRatio = frame.label;
            ctx->Log("aiUpscale: model=" + model + " " + (String)in.x + "\xC3\x97" + (String)in.y + " -> " + (String)target.x + "\xC3\x97" +
                     (String)target.y + " (" + PipelineUpscale::ModeOf(*node) + ") frame=" + frame.label +
                     (PipelineUpscale::RendersLargeSizes(model) ? " render=" + options.renderSize : String()) +
                     (transparent ? " alpha=kept" : "") + " detailChars=" + (String)details.Length());

            AiBytesResult answer = co_await AiRouter::GenerateImage(ctx, model, PipelineUpscale::Prompt(details, transparent),
                                                                    { { "image/png", EncodeBitmapPng(*paddedImage) } }, ctx->seed, false, options);
            if (!answer.ok) co_return PipelineRunResult::Fail(answer.error);
            auto rendered = EnsureRgba(DecodeImageBytes(answer.data));
            if (!rendered) co_return PipelineRunResult::Fail("provider returned an undecodable image (" + answer.mimeType + ")");

            // 3. Cut the padding off, in the answer's own pixels, and resample to the exact size
            Vec2I a = rendered->GetSize();
            int cx = (int)std::lround((double)offset.x*a.x/padded.x), cy = (int)std::lround((double)offset.y*a.y/padded.y);
            int cw = Math::Max(1, Math::Min(a.x - cx, (int)std::lround((double)in.x*a.x/padded.x)));
            int ch = Math::Max(1, Math::Min(a.y - cy, (int)std::lround((double)in.y*a.y/padded.y)));
            auto result = PipelineImageOps::Resize(*PipelineImageOps::CropPixels(*rendered, cx, cy, cw, ch), target);

            // 4. The input's shape, scaled, is the result's alpha
            auto alpha = transparent ? PipelineImageOps::Resize(*source, target) : nullptr;
            for (int y = 0; y < target.y; y++)
            {
                for (int x = 0; x < target.x; x++)
                    PipelineImageOps::Pixel(*result, x, y)[3] = alpha ? PipelineImageOps::Pixel(*alpha, x, y)[3] : 255;
            }
            co_return PipelineRunResult::Single(PipelineValue::Image(result));
        }
    };

    class AiRemoveBgNode : public PipelineNodeBase
    {
    public:
        AiRemoveBgNode()
        {
            mSchema.type = "aiRemoveBg";
            mSchema.label = "AI remove background";
            mSchema.category = PipelineNodeCategory::AI;
            mSchema.description = "Make the background of an image transparent with the image model: the subject stays exactly as it is, everything around it goes.";
            mSchema.inputs = { In("image", PipelinePortType::Image) };
            mSchema.outputs = { Out("out", PipelinePortType::Image) };
        }

        void InitNode(const Ref<PipelineNode>& node) const override
        {
            node->SetConfigString("model", GeminiProvider::newNodeImageModel);

            // The node exists to make the background transparent: only the method is a choice
            node->SetConfigBool("transparentBg", true);
            node->SetConfigString("transparentMode", "chroma");
        }

        static String BuildPrompt(const String& hint, const String& backdrop, bool native = false)
        {
            String result = native ? "The result must be the untouched subject on a transparent background and nothing else." :
                "The result must be the untouched subject on that flat backdrop and nothing else.";

            String subject = hint.IsEmpty() ?
                String("Keep the main subject - the foreground object(s) or character(s) - exactly as it appears: same shape, position, size, colors, shading, texture and art style.") :
                "The subject to keep is: " + hint + ". Keep it exactly as it appears - same shape, position, size, colors, shading, texture and art style.";

            return "Remove the background of this image. " + subject +
                " Do NOT move, resize, recolor, restyle or redraw the subject. Keep a shadow, outline or glow that belongs to the subject itself. "
                "Replace EVERYTHING that is background with " + backdrop + ": scenery, floor, sky, walls, gradients, patterns, props and clutter that are not part of the subject. "
                + result + " Output only the resulting image.";
        }

        Coroutine<PipelineRunResult> Run(const Ref<PipelineExecContext>& ctx, const Map<String, PipelineValue>& inputs,
                                         const Ref<PipelineNode>& node) override
        {
            auto imageVal = Input(inputs, "image");
            if (!imageVal || !imageVal->IsImage()) co_return PipelineRunResult::Fail("aiRemoveBg: input \"image\" is not connected");

            String model = node->GetConfigString("model", GeminiProvider::defaultImageModel);
            String hint = node->GetConfigString("hint", "").Trimed(" \n\r\t");
            auto tr = PipelineTransparency::Read(*node);
            Vector<AiImageRef> references = { { imageVal->mimeType.IsEmpty() ? String("image/png") : imageVal->mimeType, imageVal->data } };

            ctx->Log("aiRemoveBg: model=" + model + " hintChars=" + (String)hint.Length() + " mode=" + tr.mode);

            co_return co_await GenerateWithTransparency(ctx, *node, model, BuildPrompt(hint, "a flat, solid backdrop"), references,
                BuildPrompt(hint, PipelineTransparency::ChromaEraseInstruction(tr)),
                BuildPrompt(hint, "flat, solid, pure white (#FFFFFF)"),
                BuildPrompt(hint, PipelineTransparency::nativeBackdrop, true));
        }
    };

    void RegisterAiNodes()
    {
        PipelineNodeRegistry::Register(mmake<AiTextNode>());
        PipelineNodeRegistry::Register(mmake<TextEditNode>());
        PipelineNodeRegistry::Register(mmake<PromptGenNode>());
        PipelineNodeRegistry::Register(mmake<NanoBananaGenNode>());
        PipelineNodeRegistry::Register(mmake<ImageEditNode>());
        RegisterImageExtractNode();
        PipelineNodeRegistry::Register(mmake<AiRemoveBgNode>());
        PipelineNodeRegistry::Register(mmake<AiUpscaleNode>());
        RegisterImageToUiNode();
    }
}
