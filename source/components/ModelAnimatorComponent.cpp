#include "ModelAnimatorComponent.hpp"
#include "core/logger.hpp"
#include "menus/PauseMenu.hpp"

constexpr size_t ARENA_SIZE = 419192; // Number fetched from a python test file

void ModelAnimatorComponent::destroy()
{
    // Destroy all animations -> nodetracks -> std::pmr::vector instances first
    animations.clear();

    // Rewind arena so its buffer can be reused
    if (animArena)
    {
        animArena->resource.release();
    }
    // unique_ptr then destroys animArena first, then animArenaBuffer
}

void ModelAnimatorComponent::update(ae::q20_12_t /*dt*/)
{
    if (frame % currentAnimFrameDuration != 0)
    {
        return;
    }
    currentFrame++;
    // Wrap around the current frame if it exceeds the number of frames in the current animation
    if (currentFrame >= animations[currentAnimationIndex].numFrames)
    {
        if (!loopAnimation)
        {
            switchAnimation(0, true); // Stay on the last frame
        }
        else
        {
            currentFrame = 0; // Loop back to the first frame
        }
    }
}

bool ModelAnimatorComponent::loadAnimations(FILE* f, uint32_t animCount)
{
    if (animCount > MAX_ANIMATIONS)
    {
        logMessage(LogSeverity::ERROR, "Too many animations in file: " + std::to_string(animCount));
        return false;
    }

    size_t currentSize = 0;
    auto alignUp = [](size_t val, size_t align) -> size_t
    { return (align <= 1) ? val : ((val + align - 1) & ~(align - 1)); };

    animArenaBuffer = std::make_unique<uint8_t[]>(ARENA_SIZE);
    animArena = std::make_unique<AnimArena>(animArenaBuffer.get(), ARENA_SIZE);

    animations.resize(animCount);
    for (uint32_t i = 0; i < animCount; i++)
    {
        Animation_N& anim = animations[i];

        if (fread(&anim.name, 1, 32, f) != 32 || fread(&anim.numFrames, sizeof(int16_t), 1, f) != 1 ||
            fread(&anim.fps, sizeof(int16_t), 1, f) != 1)
        {
            logMessage(LogSeverity::ERROR, "Failed to read animation header " + std::to_string(i));
            return false;
        }

        uint32_t trackCount = 0;
        if (fread(&trackCount, sizeof(uint32_t), 1, f) != 1)
        {
            logMessage(LogSeverity::ERROR, "Failed to read track count for animation " + std::to_string(i));
            return false;
        }
        if (trackCount > MAX_NODE_TRACKS)
        {
            logMessage(LogSeverity::ERROR,
                       "Animation " + std::to_string(i) + " has too many tracks: " + std::to_string(trackCount));
            return false;
        }
        if (trackCount > MAX_NODE_TRACKS)
        {
            logMessage(LogSeverity::ERROR,
                       "Animation " + std::to_string(i) + " has too many tracks: " + std::to_string(trackCount));
            return false;
        }

        anim.tracks.clear();
        for (uint32_t t = 0; t < trackCount; t++)
        {
            anim.tracks.emplace_back(*animArena);
            NodeTrack& track = anim.tracks[t];

            if (fread(&track.nodeIndex, sizeof(int32_t), 1, f) != 1)
            {
                logMessage(LogSeverity::ERROR,
                           "Failed to read node index for animation " + std::to_string(i) + ", track " +
                               std::to_string(t));
                return false;
            }

            uint32_t posKeyCount = 0;
            if (fread(&posKeyCount, sizeof(uint32_t), 1, f) != 1)
            {
                logMessage(LogSeverity::ERROR,
                           "Failed to read position key count for animation " + std::to_string(i) + ", track " +
                               std::to_string(t));
                return false;
            }

            if (posKeyCount > 0)
            {
                currentSize = alignUp(currentSize, alignof(PositionKey));
                currentSize += static_cast<size_t>(posKeyCount) * sizeof(PositionKey);
                if (currentSize > ARENA_SIZE)
                {
                    logMessage(LogSeverity::ERROR, "Animation data exceeds reserved memory size");
                    return false;
                }
            }
            track.translations.resize(posKeyCount);
            for (uint32_t k = 0; k < posKeyCount; k++)
            {
                RawTrackTranslationData rawTrans;
                if (fread(&rawTrans, sizeof(RawTrackTranslationData), 1, f) != 1)
                {
                    logMessage(LogSeverity::ERROR,
                               "Failed to read position key for animation " + std::to_string(i) + ", track " +
                                   std::to_string(t) + ", key " + std::to_string(k));
                    return false;
                }
                track.translations[k].frame = rawTrans.frame;
                track.translations[k].x = rawTrans.x;
                track.translations[k].y = rawTrans.y;
                track.translations[k].z = rawTrans.z;
            }

            uint32_t rotKeyCount = 0;
            if (fread(&rotKeyCount, sizeof(uint32_t), 1, f) != 1)
            {
                logMessage(LogSeverity::ERROR,
                           "Failed to read rotation key count for animation " + std::to_string(i) + ", track " +
                               std::to_string(t));
                return false;
            }

            if (rotKeyCount > 0)
            {
                currentSize = alignUp(currentSize, alignof(QuaternionKey));
                currentSize += static_cast<size_t>(rotKeyCount) * sizeof(QuaternionKey);
                if (currentSize > ARENA_SIZE)
                {
                    logMessage(LogSeverity::ERROR, "Animation data exceeds reserved memory size");
                    return false;
                }
            }
            track.rotations.resize(rotKeyCount);
            for (uint32_t k = 0; k < rotKeyCount; k++)
            {
                RawTrackRotationData rawRot;
                if (fread(&rawRot, sizeof(RawTrackRotationData), 1, f) != 1)
                {
                    logMessage(LogSeverity::ERROR,
                               "Failed to read rotation key for animation " + std::to_string(i) + ", track " +
                                   std::to_string(t) + ", key " + std::to_string(k));
                    return false;
                }
                track.rotations[k].frame = rawRot.frame;
                track.rotations[k].x = rawRot.x;
                track.rotations[k].y = rawRot.y;
                track.rotations[k].z = rawRot.z;
                track.rotations[k].w = rawRot.w;
            }
        }
    }
    currentAnimFrameDuration = 60 / animations[0].fps;
    PauseMenu::getInstance()->setAnimatorComponent(this);
    return true;
}

void ModelAnimatorComponent::applyTransformationForNode(int nodeIndex)
{
    // Initialize defaults
    int32_t tx = 0;
    int32_t ty = 0;
    int32_t tz = 0;
    QuaternionKey rotKey{currentFrame, 0, 0, 0, 4096};

    // Fetch the translation and rotation for the current frame from the animation data
    const NodeTrack* track = findNodeTrack(&animations[currentAnimationIndex], nodeIndex);
    if (track)
    {
        if (!track->translations.empty())
        {
            PositionKey posKey = render.samplePosition(track->translations, currentFrame);
            tx = posKey.x;
            ty = posKey.y;
            tz = posKey.z;
        }
        if (!track->rotations.empty())
        {
            rotKey = render.sampleQuaternion(track->rotations, currentFrame);
        }
    }

    // Apply Translation if present
    if (tx != 0 || ty != 0 || tz != 0)
    {
        render.translateMatrix(tx, ty, tz);
    }

    // Apply Rotation
    render.rotateMatrixQuaternion(rotKey.x, rotKey.y, rotKey.z, rotKey.w);
}

void ModelAnimatorComponent::switchAnimation(uint8_t animIndex, bool loop)
{
    if (animIndex < MAX_ANIMATIONS)
    {
        currentAnimationIndex = animIndex;
        currentFrame = 0;
        loopAnimation = loop;
        currentAnimFrameDuration = 60 / animations[animIndex].fps; // Calculate frame duration based on FPS
    }
}

inline const NodeTrack* ModelAnimatorComponent::findNodeTrack(const Animation_N* anim, int32_t nodeIndex) const
{
    if (!anim)
    {
        return nullptr;
    }
    for (const NodeTrack& track : anim->tracks)
    {
        if (track.nodeIndex == nodeIndex)
        {
            return &track;
        }
    }
    return nullptr;
}

uint8_t ModelAnimatorComponent::getCurrentAnimationIndex() const
{
    return currentAnimationIndex;
}
