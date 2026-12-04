#pragma once

#include <aegis/types.hpp>
#include <etl/vector.h>
#include <memory>
#include <memory_resource>
#include <nds.h>

constexpr uint8_t MAX_NODES = 107;
constexpr uint8_t MAX_TEXTURE_COUNT = 5;
constexpr uint8_t MAX_NODE_TRACKS = 79;
constexpr uint8_t MAX_CHILDREN_COUNT = 30;
constexpr uint8_t MAX_SUBLIST_COUNT = 11;

struct AnimArena
{
    std::pmr::monotonic_buffer_resource resource;

    // Pass null_memory_resource() so it nenver falls back to the global heap if full
    AnimArena(uint8_t* buffer, size_t bytes) : resource(buffer, bytes, std::pmr::null_memory_resource())
    {
    }
};

/**
 * @brief Represents a texture used in a 3D model.
 */
struct MDL3Texture
{
    int textureID = -1;
    uint16_t width = 0;
    uint16_t height = 0;
    bool isRGBA = false;
    char name[65] = {0};

    MDL3Texture() = default;
    ~MDL3Texture() = default;
};

/**
 * @brief Represents a position keyframe in an animation.
 */
struct PositionKey
{
    int16_t frame;
    int32_t x, y, z;
};

/**
 * @brief Represents a quaternion keyframe in an animation.
 */
struct QuaternionKey
{
    int16_t frame;
    int16_t x, y, z, w;
};

/**
 * @brief Represents a track for a node in an animation.
 */
struct NodeTrack
{
    int32_t nodeIndex = -1;
    std::pmr::vector<PositionKey> translations;
    std::pmr::vector<QuaternionKey> rotations;

    NodeTrack() = default;
    explicit NodeTrack(AnimArena& arena) : translations(&arena.resource), rotations(&arena.resource)
    {
    }

    void setArena(AnimArena& arena)
    {
        translations = std::pmr::vector<PositionKey>(&arena.resource);
        rotations = std::pmr::vector<QuaternionKey>(&arena.resource);
    }
};

/**
 * @brief Represents an animation in the 3D model.
 */
struct Animation_N
{
    char name[32] = {0};
    int16_t numFrames = 0;
    int16_t fps;
    etl::vector<NodeTrack, MAX_NODE_TRACKS> tracks;
};

/**
 * @brief Represents a sublist of a node in the 3D model.
 */
struct SubList_N
{
    int32_t texSlot = -1;
    int32_t dlSize = 0;
    std::unique_ptr<uint32_t[]> displayList;
};

/**
 * @brief Represents a node in the 3D model.
 */
struct Node
{
    int32_t pid = -1;
    etl::vector<SubList_N, MAX_SUBLIST_COUNT> subLists;
    etl::vector<int8_t, MAX_CHILDREN_COUNT> children;
};

/**
 * @brief Represents a 3D model with nodes, textures, and animations.
 */
struct MDL3Model
{
    uint32_t nodeCount = 0;
    uint32_t texCount = 0;
    ae::q20_12_t scale{1}; ///< Scale that restores the size the converter shrank the model from.
    etl::vector<MDL3Texture, MAX_TEXTURE_COUNT> textures;
    etl::vector<Node, MAX_NODES> nodes;
    etl::vector<int8_t, 1> roots;
    MDL3Model() = default;
    ~MDL3Model() = default;
};

#pragma pack(push, 1)
/**
 * @brief Represents the header of a raw texture file.
 * @note This struct is to be used for reading the texture header from a file.
 */
struct RawTextureHeader
{
    char name[64];
    uint16_t width;
    uint16_t height;
    uint8_t isRGBA;
    uint8_t pad[3];
};

/**
 * @brief Represents the header of a raw model file.
 * @note This struct is to be used for reading the model header from a file.
 */
struct RawModelHeader
{
    char magic[4];
    uint32_t nodeCount = 0;
    uint32_t animCount = 0;
    uint32_t texCount = 0;
    int32_t scale = 0; ///< Raw q20.12 scale that restores the model's size.
};

/// Must match the header packed by write_mdl_file in tools/converters/glb_utils.py.
static_assert(sizeof(RawModelHeader) == 20, "RawModelHeader must match the MDL3 header written by the converters");

/**
 * @brief Represents the header of a raw node file.
 * @note This struct is to be used for reading the node header from a file.
 */
struct RawNodeHeader
{
    int32_t pid = -1;
    uint32_t subListCount = 0;
};

/**
 * @brief Represent the data for a translation keyframe in an animation track.
 * @note This struct is to be used for reading translation keyframes from a file.
 */
struct RawTrackTranslationData
{
    int16_t frame;
    int32_t x;
    int32_t y;
    int32_t z;
};

/**
 * @brief Represent the data for a rotation keyframe in an animation track.
 * @note This struct is to be used for reading rotation keyframes from a file.
 */
struct RawTrackRotationData
{
    int16_t frame;
    int16_t x;
    int16_t y;
    int16_t z;
    int16_t w;
};
#pragma pack(pop)

namespace
{
constexpr PositionKey defaultPositionKey{0, 0, 0, 0};
constexpr QuaternionKey defaultQuaternionKey{0, 0, 0, 0, 4096};
}; // namespace
