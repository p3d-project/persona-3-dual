/**
 * @file ModelAnimatorComponent.hpp
 * @brief Contains animation data for an associated model component.
 * @author Gregory Munro (ggmini)
 */

#pragma once

#include "managers/RenderManager.hpp"
#include "types/aeTypes.hpp"

#include <aegis/component.hpp>
#include <memory>
#include <string>

extern volatile int32_t frame;

constexpr uint8_t MAX_ANIMATIONS = 24;

class ModelAnimatorComponent : public ae::Component
{
  public:
    static constexpr ae::ComponentTypeID TYPE_ID = static_cast<ae::ComponentTypeID>(ComponentType::ModelAnimator);

    void Init() override
    {
    }

    void Destroy() override
    {
    }

    /**
     * @brief Increments the current frame counter.
     */
    void Update(ae::q20_12_t /*dt*/) override;

    ae::ComponentTypeID GetType() const override
    {
        return TYPE_ID;
    }

    bool loadAnimations(FILE* file, uint32_t animCount);

    void applyTransformationForNode(int nodeIndex);

    void switchAnimation(uint8_t animIndex, bool loop = false);

  protected:
    void SubmitToManager() override
    {
    }

  private:
    etl::vector<Animation_N, MAX_ANIMATIONS> animations;

    const NodeTrack* findNodeTrack(const Animation_N* anim, int32_t nodeIndex) const;

    uint8_t currentAnimationIndex = 0;
    int16_t currentFrame = 0;

    bool loopAnimation = false;

    RenderManager& render = RenderManager::GetInstance();
};
