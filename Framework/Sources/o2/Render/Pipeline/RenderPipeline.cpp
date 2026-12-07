#include "o2/stdafx.h"
#include "RenderPipeline.h"

#include "o2/Render/Render.h"

namespace o2
{
    RenderPipeline::RenderPipeline()
    {}

    RenderPipeline::RenderPipeline(const RenderPipeline& other)
    {
        for (auto& pass : other.mPasses)
            mPasses.Add(pass->CloneAsRef<RenderPass>());
    }

    void RenderPipeline::AddPass(const Ref<RenderPass>& pass)
    {
        mPasses.Add(pass);
    }

    void RenderPipeline::InsertPass(const Ref<RenderPass>& pass, int position)
    {
        mPasses.Insert(pass, position);
    }

    void RenderPipeline::RemovePass(const Ref<RenderPass>& pass)
    {
        mPasses.Remove(pass);
    }

    const Vector<Ref<RenderPass>>& RenderPipeline::GetPasses() const
    {
        return mPasses;
    }

    void RenderPipeline::Execute(RenderPassContext& context)
    {
        context.pipeline = this;

        // Without a render (headless) the passes run unlabeled
        bool labeled = Render::IsSingletonInitialzed();
        const char* label = labeled ? o2Render.GetPassLabel() : nullptr;
        for (auto& pass : mPasses)
        {
            if (!pass || !pass->IsEnabled())
                continue;

            const String& name = pass->GetType().GetName();
            PROFILE_SAMPLE_NAMED(name.Data(), name);
            if (labeled)
                o2Render.SetPassLabel(name.Data());

            pass->Execute(context);
        }

        if (labeled)
            o2Render.SetPassLabel(label);
    }
}
// --- META ---

DECLARE_CLASS(o2::RenderPipeline, o2__RenderPipeline);
// --- END META ---
