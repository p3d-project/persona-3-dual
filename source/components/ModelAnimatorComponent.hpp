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
#include <vector>

extern volatile int32_t frame;

class ModelAnimatorComponent : public ae::Component
{
  public:
    static constexpr ae::ComponentTypeID TYPE_ID = static_cast<ae::ComponentTypeID>(ComponentType::ModelAnimator);

    void init() override
    {
    }

    void destroy() override;

    /**
     * @brief Increments the current frame counter.
     */
    void update(ae::q20_12_t /*dt*/) override;

    ae::ComponentTypeID getType() const override
    {
        return TYPE_ID;
    }

    /**
     * @brief Loads the animation data from a given MDL file
     *
     * @param file The already opened file
     * @param animCount The animation count from the header of the file
     * @return Whether or not the animation data loaded correctly.
     */
    bool loadAnimations(FILE* file, uint32_t animCount);

    /**
     * @brief Applies the animation transformations for a given node at the current frame in the animation.
     *
     * @param nodeIndex The node to apply the transformations for.
     * @note This will transform the entire current matrix. This method does not make any drawing calls, only matrix transformations.
     */
    void applyTransformationForNode(int nodeIndex);

    /**
     * @brief Changes the current animation.
     *
     * @param animIndex The index of the animation to switch to.
     * @param loop Whether this animation should loop. If false, the animation will change to the animation at index 0, once this animation finishes.
     */
    void switchAnimation(uint8_t animIndex, bool loop = false);

    /**
     * @brief Gets the index of the current animation
     *
     * @return uint8_t The current animation's index
     */
    uint8_t getCurrentAnimationIndex() const;

  protected:
    void submitToManager() override
    {
    }

  private:
    std::unique_ptr<uint8_t[]> animArenaBuffer;
    std::unique_ptr<AnimArena> animArena;
    etl::vector<Animation_N, MAX_ANIMATIONS> animations;

    /**
     * @brief Helper function with guards to get the correct Node Track.
     *
     * @param anim The animation struct to search in
     * @param nodeIndex The node to find the track for
     * @return const NodeTrack* A pointer to the desired NodeTrack.
     */
    inline const NodeTrack* findNodeTrack(const Animation_N* anim, int32_t nodeIndex) const;

    uint8_t currentAnimationIndex = 0;
    int16_t currentFrame = 0;
    int8_t currentAnimFrameDuration = 2; ///< The number of frames to wait before advancing the animation.

    bool loopAnimation = false;

    RenderManager& render = RenderManager::getInstance();
};
