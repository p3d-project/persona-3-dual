/**
 * @file SFXComponent.hpp
 * @brief Orchestrates sfx
 * @author Taha Rashid (TheBossT910 / thebosst)
 */

#pragma once
#include "managers/AudioManager.hpp"
#include "types/AudioTypes.hpp"
#include "types/aeTypes.hpp"
#include <aegis/component.hpp>
#include <string>

class SFXComponent : public ae::Component
{
  public:
    static constexpr ae::ComponentTypeID TYPE_ID = static_cast<ae::ComponentTypeID>(ComponentType::SFX);
    void init() override
    {
    }

    /**
     * @brief Automatically stops all SFX audio from playing
     */
    void destroy() override;

    void update(ae::q20_12_t /*dt*/) override
    {
    }

    ae::ComponentTypeID getType() const override
    {
        return TYPE_ID;
    }

    /**
     * @brief Play the specified SFX
     *
     * @param sfx the SFX to play
     * @param volume the volume of the SFX. Range is from 0 (silent) to 255 (normal)
     * @param panning the direction to play the sound effect (left to right). Range is from 0 (far left) to 255 (far right); 128 is centred
     */
    void playSFX(SFX sfx, int volume = 255, int panning = 128);

    /**
     * @brief Stops all SFX audio from playing
     */
    void stopSFX();

  protected:
    void submitToManager() override
    {
    }

  private:
    AudioManager& am = AudioManager::getInstance();
};
