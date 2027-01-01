#include "SFXComponent.hpp"

void SFXComponent::destroy()
{
    stopSFX();
}

void SFXComponent::playSFX(SFX sfx, int volume, int panning)
{
    stopSFX();
    am.playSFX(sfx, volume, panning);
}

void SFXComponent::stopSFX()
{
    am.stopSFX();
}
