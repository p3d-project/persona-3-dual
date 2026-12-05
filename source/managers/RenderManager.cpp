#include "RenderManager.hpp"
#include "core/logger.hpp"
#include <nds.h>
#include <string>

static constexpr int32_t ONE_Q12 = 1 << 12;

/**
 * @brief Converts a raw texture dimension in pixels to the corresponding
 *        libnds TEXTURE_SIZE_* enum value.
 *
 * @param size Texture width/height in pixels. Expected to be one of the
 *             power-of-two values 8, 16, 32, 64, 128, 256, 512, or 1024.
 * @return The matching TEXTURE_SIZE_* constant, or TEXTURE_SIZE_8 as a
 *         fallback if @p size does not match a supported value (a message
 *         is also printed to the debug console in that case).
 */
static int textureSizeEnum(int size)
{
    switch (size)
    {
    case 8:
        return TEXTURE_SIZE_8;
    case 16:
        return TEXTURE_SIZE_16;
    case 32:
        return TEXTURE_SIZE_32;
    case 64:
        return TEXTURE_SIZE_64;
    case 128:
        return TEXTURE_SIZE_128;
    case 256:
        return TEXTURE_SIZE_256;
    case 512:
        return TEXTURE_SIZE_512;
    case 1024:
        return TEXTURE_SIZE_1024;
    default:
        logMessage(LogSeverity::WARNING, "Invalid texture size: " + std::to_string(size));
        return TEXTURE_SIZE_8;
    }
}

inline int64_t isqrt64(int64_t v)
{
    if (v <= 0)
    {
        return 0;
    }

    const uint64_t n = static_cast<uint64_t>(v);
    if (n < 4)
    {
        return 1;
    }

    // Initial guess near sqrt(n) using leading-zero count (GCC/Clang)
    const int leadingZeros = __builtin_clzll(n);
    const int bitLen = 64 - leadingZeros;
    uint64_t x = 1ULL << ((bitLen + 1) >> 1);

    for (int i = 0; i < 6; ++i)
    {
        uint64_t next = (x + n / x) >> 1;
        if (next >= x)
        {
            break;
        }
        x = next;
    }

    while (x * x > n)
    {
        --x;
    }
    return static_cast<int64_t>(x);
}

static inline int16_t clampToInt16(int32_t v)
{
    if (v > 32767)
    {
        return 32767;
    }
    if (v < -32768)
    {
        return -32768;
    }
    return static_cast<int16_t>(v);
}

void RenderManager::initialize3DView(View3DConfig config)
{
    glInit();

    glEnable(config.settings);
    glClearColor(config.clearColor.red, config.clearColor.green, config.clearColor.blue, config.clearColor.alpha);
    glClearPolyID(config.clearPolyID);
    glClearDepth(config.clearDepth);

    glViewport(0, 0, 255, 191);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspectivef32((int)(config.fov * DEGREE_MODIFIER),
                      config.aspect.raw_value(),
                      config.nearPlane.raw_value(),
                      floattof32(config.farPlane));

    if (config.outlineColor != -1)
    {
        glSetOutlineColor(0, config.outlineColor);
    }

    if (config.fogColor.red != -1)
    {
        glFogColor(config.fogColor.red, config.fogColor.green, config.fogColor.blue, config.fogColor.alpha);

        // How much depth difference there is between table entries
        glFogShift(config.shift);
        // Depth at which the fog starts
        glFogOffset(config.depth);

        // generate linear density table
        uint8_t density = 0;
        for (uint8_t i = 0; i < 32; ++i) // it has 32 steps
        {
            glFogDensity(i, density);
            // exponentially increase mass the furthur back the fog is
            density += (config.mass * i) >> 2;

            // entries are 7 bit, so cap the density to 127
            if (density > 127)
            {
                density = 127;
            }
        }
    }

    glPolyFmt(config.polyParams);
}

void RenderManager::cleanup3DView()
{
    activeTexture = -1;
    glClearColor(0, 0, 0, 31);
    glClearDepth(0x7FFF);
    glFlush(0);
}

bool RenderManager::uploadTexture(int& textureID,
                                  const GL_TEXTURE_TYPE_ENUM texType,
                                  const int sizeX,
                                  const int sizeY,
                                  int param,
                                  const void* texture)
{
    if (texture == nullptr)
    {
        logMessage(LogSeverity::WARNING, "Called with null texture data");
        return false;
    }

    if (textureID != -1 && textureID != 0)
    {
        glDeleteTextures(1, &textureID);
        textureID = -1;
    }

    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_2D, textureID);

    /// glTexImage2D can return 0 on failure, we can use this to catch out of VRAM errors, etc.
    int res =
        glTexImage2D(GL_TEXTURE_2D, 0, texType, textureSizeEnum(sizeX), textureSizeEnum(sizeY), 0, param, texture);
    if (!res)
    {
        logMessage(LogSeverity::ERROR, "glTexImage2D failed to upload texture");
        return false;
    }
    return true;
}

void RenderManager::renderModelComponent(MDL3Model& model)
{
    for (const Node& node : model.nodes)
    {
        for (const SubListN& sl : node.subLists)
        {
            // Guard against texture ID's that are out of bounds or corrupted. Use no texture in that case.
            const int textureID = sl.texSlot >= 0 && static_cast<size_t>(sl.texSlot) < model.textures.size()
                                      ? model.textures[sl.texSlot].textureID
                                      : -1;
            renderDisplayList(sl.displayList.get(), textureID);
        }
    }
}

void RenderManager::renderModelNode(const Node& node, const etl::vector<MDL3Texture, 5>& textures)
{
    for (const SubListN& sl : node.subLists)
    {
        // Guard against texture ID's that are out of bounds or corrupted. Use no texture in that case.
        const int textureID =
            sl.texSlot >= 0 && static_cast<size_t>(sl.texSlot) < textures.size() ? textures[sl.texSlot].textureID : -1;
        renderDisplayList(sl.displayList.get(), textureID);
    }
}

void RenderManager::renderModelComponent(MDL3Model& model,
                                         ae::q20_12_t posX,
                                         ae::q20_12_t posY,
                                         ae::q20_12_t posZ,
                                         uint32_t rotX,
                                         uint32_t rotY,
                                         uint32_t rotZ,
                                         ae::q20_12_t scale)
{
    glPushMatrix();
    if (posX.raw_value() || posY.raw_value() || posZ.raw_value())
    {
        glTranslatef32(posX.raw_value(), posY.raw_value(), posZ.raw_value());
    }
    if (rotX)
    {
        glRotatef32(rotX, 1, 0, 0);
    }
    if (rotY)
    {
        glRotatef32(rotY, 0, 1, 0);
    }
    if (rotZ)
    {
        glRotatef32(rotZ, 0, 0, 1);
    }
    if (scale.raw_value() != ONE_Q12)
    {
        glScalef32(scale.raw_value(), scale.raw_value(), scale.raw_value());
    }

    for (const Node& node : model.nodes)
    {
        renderModelNode(node, model.textures);
    }

    glPopMatrix(1);
}

void RenderManager::renderTexturedBillboard(
    BillboardData bb, const int texture, bool faceCamera, ae::q20_12_t camX, ae::q20_12_t camY, ae::q20_12_t camZ)
{
    if (texture != -1 && texture != activeTexture)
    {
        glBindTexture(GL_TEXTURE_2D, texture);
        activeTexture = texture;
    }
    glBegin(GL_QUADS);

    ae::q4_12_t rX{1}, rY{0}, rZ{0};
    ae::q4_12_t uX{0}, uY{1}, uZ{0};

    if (faceCamera)
    {
        //cast to 32 bit type for conversion first
        ae::q20_12_t bx = ae::q20_12_t::from_raw_value(static_cast<int32_t>(bb.x.raw_value()));
        ae::q20_12_t bz = ae::q20_12_t::from_raw_value(static_cast<int32_t>(bb.z.raw_value()));

        ae::q20_12_t dx = camX - bx;
        ae::q20_12_t dz = camZ - bz;

        // Offset to align model pivot with NDS camera origin
        ae::q20_12_t dist = math.length(dx, dz, ae::q20_12_t{0});

        if (dist > ae::q20_12_t{0.001})
        {
            dx = math.div(dx, dist);
            dz = math.div(dz, dist);
        }

        // narrow type
        rX = ae::q4_12_t::from_raw_value(static_cast<int16_t>(dz.raw_value()));
        rZ = ae::q4_12_t::from_raw_value(static_cast<int16_t>((-dx).raw_value()));
    }

    ae::q4_12_t rx = rX * bb.halfWidth;
    ae::q4_12_t ry = rY * bb.halfWidth;
    ae::q4_12_t rz = rZ * bb.halfWidth;

    ae::q4_12_t ux = uX * bb.halfHeight;
    ae::q4_12_t uy = uY * bb.halfHeight;
    ae::q4_12_t uz = uZ * bb.halfHeight;

    glTexCoord2t16(bb.u0.raw_value(), bb.v1.raw_value());
    glVertex3v16((bb.x - rx - ux).raw_value(), (bb.y - ry - uy).raw_value(), (bb.z - rz - uz).raw_value());

    glTexCoord2t16(bb.u1.raw_value(), bb.v1.raw_value());
    glVertex3v16((bb.x + rx - ux).raw_value(), (bb.y + ry - uy).raw_value(), (bb.z + rz - uz).raw_value());

    glTexCoord2t16(bb.u1.raw_value(), bb.v0.raw_value());
    glVertex3v16((bb.x + rx + ux).raw_value(), (bb.y + ry + uy).raw_value(), (bb.z + rz + uz).raw_value());

    glTexCoord2t16(bb.u0.raw_value(), bb.v0.raw_value());
    glVertex3v16((bb.x - rx + ux).raw_value(), (bb.y - ry + uy).raw_value(), (bb.z - rz + uz).raw_value());

    glEnd();
}

void RenderManager::renderDisplayList(const void* displayList, const int texture)
{
    if (!displayList)
    {
        return;
    }

    if (texture != -1 && texture != activeTexture)
    {
        glBindTexture(GL_TEXTURE_2D, texture);
        activeTexture = texture;
    }

    glCallList(displayList);
}

void RenderManager::translateMatrix(int32_t x, int32_t y, int32_t z)
{
    glTranslatef32(x, y, z);
}

void RenderManager::rotateMatrixEuler(ae::q20_12_t x, ae::q20_12_t y, ae::q20_12_t z)
{
    if (x.raw_value())
    {
        glRotatef32(x.raw_value(), 1, 0, 0);
    }
    if (y.raw_value())
    {
        glRotatef32(y.raw_value(), 0, 1, 0);
    }
    if (z.raw_value())
    {
        glRotatef32(z.raw_value(), 0, 0, 1);
    }
}

void RenderManager::rotateMatrixEuler(ae::angle16_t x, ae::angle16_t y, ae::angle16_t z)
{
    if (x)
    {
        glRotateXi(x);
    }
    if (y)
    {
        glRotateYi(y);
    }
    if (z)
    {
        glRotateZi(z);
    }
}

void RenderManager::rotateMatrixQuaternion(int16_t x, int16_t y, int16_t z, int16_t w)
{
    int32_t xx = (x * x) >> 11;
    int32_t yy = (y * y) >> 11;
    int32_t zz = (z * z) >> 11;
    int32_t xy = (x * y) >> 11;
    int32_t xz = (x * z) >> 11;
    int32_t yz = (y * z) >> 11;
    int32_t wx = (w * x) >> 11;
    int32_t wy = (w * y) >> 11;
    int32_t wz = (w * z) >> 11;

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

void RenderManager::scaleMatrix(ae::q20_12_t scale)
{
    glScalef32(scale.raw_value(), scale.raw_value(), scale.raw_value());
}

void RenderManager::pushMatrix()
{
    glPushMatrix();
}

void RenderManager::popMatrix()
{
    glPopMatrix(1);
}

void RenderManager::setMatrixModeModelView()
{
    glMatrixMode(GL_MODELVIEW);
}

void RenderManager::deleteTexture(int& texture)
{
    if (texture != -1)
    {
        glDeleteTextures(1, &texture);
        texture = -1;
    }
}

PositionKey RenderManager::samplePosition(const std::pmr::vector<PositionKey>& keys, int16_t frame) const
{
    if (keys.empty())
    {
        return DEFAULT_POSITION_KEY; // Guard against empty keys
    }
    if (keys.size() == 1 || frame < keys.front().frame)
    {
        return keys.front(); // Clamp start of keys or there is only one key
    }
    if (frame >= keys.back().frame)
    {
        return keys.back(); // Clamp end of keys
    }

    for (size_t i = 0; i < keys.size() - 1; i++)
    {
        if (frame >= keys[i].frame && frame <= keys[i + 1].frame) // Find correct keyframe span
        {
            const int32_t span = static_cast<int32_t>(keys[i + 1].frame) - static_cast<int32_t>(keys[i].frame);
            if (span <= 0)
            {
                return keys[i]; // Guard against division by zero or negative
            }
            const ae::q20_12_t t =
                ae::q20_12_t{static_cast<int32_t>(frame) - static_cast<int32_t>(keys[i].frame)} / ae::q20_12_t{span};

            // Interpolate between the two keys & return result
            PositionKey result;
            result.frame = frame;
            result.x = keys[i].x + static_cast<int32_t>(t * ae::q20_12_t{keys[i + 1].x - keys[i].x});
            result.y = keys[i].y + static_cast<int32_t>(t * ae::q20_12_t{keys[i + 1].y - keys[i].y});
            result.z = keys[i].z + static_cast<int32_t>(t * ae::q20_12_t{keys[i + 1].z - keys[i].z});
            return result;
        }
    }
    return keys.back(); // Fallback return
}

QuaternionKey RenderManager::sampleQuaternion(const std::pmr::vector<QuaternionKey>& keys, int16_t frame) const
{
    if (keys.empty())
    {
        return DEFAULT_QUATERNION_KEY; // Guard against empty keys
    }
    if (keys.size() == 1 || frame <= keys.front().frame)
    {
        return keys.front(); // Clamp start of keys or there is only one key
    }
    if (frame >= keys.back().frame)
    {
        return keys.back(); // Clamp end of keys
    }

    for (std::size_t i = 0; i + 1 < keys.size(); ++i)
    {
        if (frame >= keys[i].frame && frame <= keys[i + 1].frame) // Find correct keyframe span
        {
            if (frame == keys[i].frame)
            {
                return keys[i];
            }
            if (frame == keys[i + 1].frame)
            {
                return keys[i + 1];
            }

            const int32_t span = static_cast<int32_t>(keys[i + 1].frame) - static_cast<int32_t>(keys[i].frame);
            if (span <= 0)
            {
                return keys[i]; // Guard against division by zero or negative
            }

            const int32_t elapsed = static_cast<int32_t>(frame) - static_cast<int32_t>(keys[i].frame);
            const ae::q20_12_t t = ae::q20_12_t::from_raw_value(divf32(elapsed << 12, span << 12));

            // Interpolate between the two keys & return result
            const QuaternionKey& q1 = keys[i];
            int16_t q2x = keys[i + 1].x;
            int16_t q2y = keys[i + 1].y;
            int16_t q2z = keys[i + 1].z;
            int16_t q2w = keys[i + 1].w;

            const int64_t dot = static_cast<int64_t>(q1.x) * q2x + static_cast<int64_t>(q1.y) * q2y +
                                static_cast<int64_t>(q1.z) * q2z + static_cast<int64_t>(q1.w) * q2w;

            if (dot < 0)
            {
                q2x = static_cast<int16_t>(-q2x);
                q2y = static_cast<int16_t>(-q2y);
                q2z = static_cast<int16_t>(-q2z);
                q2w = static_cast<int16_t>(-q2w);
            }

            // Unpack 4.12 values into q20_12_t
            const ae::q20_12_t x1 = ae::q20_12_t::from_raw_value(q1.x);
            const ae::q20_12_t y1 = ae::q20_12_t::from_raw_value(q1.y);
            const ae::q20_12_t z1 = ae::q20_12_t::from_raw_value(q1.z);
            const ae::q20_12_t w1 = ae::q20_12_t::from_raw_value(q1.w);

            const ae::q20_12_t x2 = ae::q20_12_t::from_raw_value(q2x);
            const ae::q20_12_t y2 = ae::q20_12_t::from_raw_value(q2y);
            const ae::q20_12_t z2 = ae::q20_12_t::from_raw_value(q2z);
            const ae::q20_12_t w2 = ae::q20_12_t::from_raw_value(q2w);

            // Interpolate
            const int32_t rx = (x1 + t * (x2 - x1)).raw_value();
            const int32_t ry = (y1 + t * (y2 - y1)).raw_value();
            const int32_t rz = (z1 + t * (z2 - z1)).raw_value();
            const int32_t rw = (w1 + t * (w2 - w1)).raw_value();

            // Length squared in 4.12 units: (raw^2) >> 12 gives 4.12 squared length (4096 = 1.0)
            const int64_t lenSq12 = (static_cast<int64_t>(rx) * rx + static_cast<int64_t>(ry) * ry +
                                     static_cast<int64_t>(rz) * rz + static_cast<int64_t>(rw) * rw) >>
                                    12;

            if (lenSq12 <= 0)
            {
                return q1;
            }

            // Compute reciprocal length in 4.12 (invLen12 = 4096 / sqrt(lenSq12))
            const int32_t len12 = static_cast<int32_t>(isqrt64(lenSq12 << 12));
            if (len12 <= 0)
            {
                return q1;
            }

            const int32_t invLen12 = divf32(ONE_Q12 << 12, len12 << 12);

            // Linearly interpolate 120_12_t values
            const ae::q20_12_t rx = x1 + t * (x2 - x1);
            const ae::q20_12_t ry = y1 + t * (y2 - y1);
            const ae::q20_12_t rz = z1 + t * (z2 - z1);
            const ae::q20_12_t rw = w1 + t * (w2 - w1);

            const int64_t xRaw = static_cast<int64_t>(rx.raw_value());
            const int64_t yRaw = static_cast<int64_t>(ry.raw_value());
            const int64_t zRaw = static_cast<int64_t>(rz.raw_value());
            const int64_t wRaw = static_cast<int64_t>(rw.raw_value());

            const int64_t lenSq24 = xRaw * xRaw + yRaw * yRaw + zRaw * zRaw + wRaw * wRaw;
            const int64_t lenRaw12 = isqrt64(lenSq24);

            if (lenRaw12 <= 0)
            {
                return q1;
            }

            QuaternionKey result;
            result.frame = frame;
            result.x = clampToInt16(static_cast<int32_t>((static_cast<int64_t>(rx) * invLen12) >> 12));
            result.y = clampToInt16(static_cast<int32_t>((static_cast<int64_t>(ry) * invLen12) >> 12));
            result.z = clampToInt16(static_cast<int32_t>((static_cast<int64_t>(rz) * invLen12) >> 12));
            result.w = clampToInt16(static_cast<int32_t>((static_cast<int64_t>(rw) * invLen12) >> 12));
            return result;
        }
    }
    return keys.back(); // Fallback return
}
