#include "ModelAnimatorComponent.hpp"

constexpr int8_t REFRESH_RATE = 60 / 30; // equal to 2

void ModelAnimatorComponent::Update(ae::q20_12_t /*dt*/)
{
    if (frame % REFRESH_RATE != 0)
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
    animations.resize(animCount);
    for (uint32_t i = 0; i < animCount; i++)
    {
        Animation_N& anim = animations[i];

        if (fread(&anim.name, 1, 32, f) != 32 || fread(&anim.numFrames, sizeof(int16_t), 1, f) != 1 ||
            fread(&anim.fps, sizeof(int16_t), 1, f) != 1)
        {
            return false;
        }

        uint32_t trackCount = 0;
        if (fread(&trackCount, sizeof(uint32_t), 1, f) != 1)
        {
            return false;
        }

        anim.tracks.resize(trackCount);
        for (uint32_t t = 0; t < trackCount; t++)
        {
            NodeTrack& track = anim.tracks[t];
            if (fread(&track.nodeIndex, sizeof(int32_t), 1, f) != 1)
            {
                return false;
            }

            uint32_t posKeyCount = 0;
            if (fread(&posKeyCount, sizeof(uint32_t), 1, f) != 1)
            {
                return false;
            }

            track.translations.resize(posKeyCount);
            for (uint32_t k = 0; k < posKeyCount; k++)
            {
                RawTrackTranslationData rawTrans;
                if (fread(&rawTrans, sizeof(RawTrackTranslationData), 1, f) != 1)
                {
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
                return false;
            }

            track.rotations.resize(rotKeyCount);
            for (uint32_t k = 0; k < rotKeyCount; k++)
            {
                RawTrackRotationData rawRot;
                if (fread(&rawRot, sizeof(RawTrackRotationData), 1, f) != 1)
                {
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
    int32_t xx = (rotKey.x * rotKey.x) >> 11;
    int32_t yy = (rotKey.y * rotKey.y) >> 11;
    int32_t zz = (rotKey.z * rotKey.z) >> 11;
    int32_t xy = (rotKey.x * rotKey.y) >> 11;
    int32_t xz = (rotKey.x * rotKey.z) >> 11;
    int32_t yz = (rotKey.y * rotKey.z) >> 11;
    int32_t wx = (rotKey.w * rotKey.x) >> 11;
    int32_t wy = (rotKey.w * rotKey.y) >> 11;
    int32_t wz = (rotKey.w * rotKey.z) >> 11;

    m3x3 rotMatrix;
    rotMatrix.m[0] = 4096 - (yy + zz);
    rotMatrix.m[1] = xy + wz;
    rotMatrix.m[2] = xz - wy;
    rotMatrix.m[3] = xy - wz;
    rotMatrix.m[4] = 4096 - (xx + zz);
    rotMatrix.m[5] = yz + wx;
    rotMatrix.m[6] = xz + wy;
    rotMatrix.m[7] = yz - wx;
    rotMatrix.m[8] = 4096 - (xx + yy);

    glMultMatrix3x3(&rotMatrix);
}

void ModelAnimatorComponent::switchAnimation(uint8_t animIndex, bool loop)
{
    if (animIndex < animations.size())
    {
        currentAnimationIndex = animIndex;
        currentFrame = 0;
        loopAnimation = loop;
    }
}

inline const NodeTrack* ModelAnimatorComponent::findNodeTrack(const Animation_N* anim, int32_t nodeIndex) const
{
    if (!anim)
    {
        return nullptr;
    }
    if (nodeIndex >= 0 && static_cast<size_t>(nodeIndex) < anim->tracks.size())
    {
        return &anim->tracks[nodeIndex];
    }
    return nullptr;
}
