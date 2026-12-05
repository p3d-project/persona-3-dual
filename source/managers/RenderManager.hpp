/**
 * @file RenderManager.hpp
 * @brief Manager for hardware specific rendering functionse
 * @author Gregory Munro (ggmini)
 */

#pragma once
#include "managers/MathManager.hpp"
#include "types/EnvironmentTypes.hpp"
#include "types/ModelTypes.hpp"
#include "types/RenderTypes.hpp"
#include <aegis/manager.hpp>

class RenderManager : public ae::Manager, public ae::Singleton<RenderManager>
{
  public:
    void init() override
    {
    }

    void process() override
    {
    }

    void shutdown() override
    {
    }

    /**
     * @brief Initialize a new 3D view.
     * @param config The configuration for the 3D view.
     *
     * @details This function initializes the 3D view with the specified configuration.
     * It does all of the general configuration, and also activates Fog and Outlines if they are present in the configuration.
     *
     * @note This function will check config.outlineColor and config.fogRed respectively to determine if outlins or fog need to be enabled.
     * If these values are -1, then that feature will not be enabled. The general setting for these features is not affected.
     * This means if these values are -1, GL_FOG or GL_OUTLINE should not be activated in config.settings, else they will work of default data.
     * In turn GL_FOG or GL_OUTLINE will need to be activated in config.settings if they are desired, as this is not handled automatically.
     */
    void initialize3DView(View3DConfig config);

    /**
     * @brief Cleans up the 3D view, resetting the state.
     */
    void cleanup3DView();

    /**
     * @brief Uploads a texture to the GPU.
     *
     * @param textureID The ID of the texture to upload.
     * @param texType The type of the texture to upload (i.e. RGB16, RGBA, ...).
     * @param sizeX The width of the texture in pixels.
     * @param sizeY The height of the texture in pixels.
     * @param param The parameters of the texture.
     * @param bitmap Pointer to the texture data to load.
     * @return True if the texture was successfully uploaded, false otherwise.
     *
     * @note Will delete old texture if textureID is not -1, and will set textureID to the new texture ID.
     */
    bool uploadTexture(int& textureID,
                       const GL_TEXTURE_TYPE_ENUM texType,
                       const int sizeX,
                       const int sizeY,
                       int param,
                       const void* bitmap);

    /**
     * @brief Renders a MDL3 model.
     *
     * @param model The 3D model to render.
     *
     * @note This function will render the model at the origin (0, 0, 0) with no rotation or scaling applied.
     * It is intended for environment models. There is a separate function for rendering with transformations.
     */
    void renderModelComponent(MDL3Model& model);

    /**
     * @brief Renders a MDL3 model.
     *
     * @param model The 3D model to render.
     * @param posX The X position of the model.
     * @param posY The Y position of the model.
     * @param posZ The Z position of the model.
     * @param rotX The X rotation of the model.
     * @param rotY The Y rotation of the model.
     * @param rotZ The Z rotation of the model.
     * @param scale The scale of the model (default 1).
     */
    void renderModelComponent(MDL3Model& model,
                              ae::q20_12_t posX,
                              ae::q20_12_t posY,
                              ae::q20_12_t posZ,
                              uint32_t rotX,
                              uint32_t rotY,
                              uint32_t rotZ,
                              ae::q20_12_t scale = ae::q20_12_t{1});

    void RenderModelNode(const Node& node, const std::vector<MDL3Texture>& textures);

    /**
     * @brief Renders a single node of a MDL3 model.
     *
     * @param node The node to render.
     * @param textures The model's textures
     */
    void renderModelNode(const Node& node, const etl::vector<MDL3Texture, 5>& textures);

    /**
     * @brief Renders a textured billboard.
     *
     * @param bb The billboard data to render.
     * @param texture The ID of the texture to use for rendering.
     * @param faceCamera Whether the billboard should face the camera.
     * @param camX The X position of the camera.
     * @param camY The Y position of the camera.
     * @param camZ The Z position of the camera.
     */
    void renderTexturedBillboard(
        BillboardData bb, const int texture, bool faceCamera, ae::q20_12_t camX, ae::q20_12_t camY, ae::q20_12_t camZ);

    // TODO: make this function inline
    /**
     * @brief Renders a textured model.
     *
     * @param displayList Pointer to the display list of the model to render.
     * @param texture The ID of the texture to use for rendering.
     *
     * @warning This function should not be used outside of RenderManager as it will soon be inlined & private.
     * Calls from outside of RenderManager should start using renderMeshComponent() instead.
     */
    void renderDisplayList(const void* displayList, const int texture);

    // Todo: consider combined push and translate/rotate function

    void TranslateMatrix(int32_t x, int32_t y, int32_t z);

    void RotateMatrix(int32_t x, int32_t y, int32_t z, int32_t w);

    void PushMatrix();

    void PopMatrix();

    /**
     * @brief Moves the current matrix by the given coordinates.
     *
     * @param x Moves the current matrix along the x-axis
     * @param y Moves the current matrix along the y-axis
     * @param z Moves the current matrix along the z-axis
     */
    void translateMatrix(int32_t x, int32_t y, int32_t z);

    /**
     * @brief Rotates the current matrix by the given euler angles.
     *
     * @param x How much to rotate on the x-axis
     * @param y How much to rotate on the y-axis
     * @param z How much to rotate on the z axis
     */
    void rotateMatrixEuler(ae::q20_12_t x, ae::q20_12_t y, ae::q20_12_t z);

    /**
     * @brief Rotates the current matrix by the given euler angles.
     *
     * @param x How much to rotate on the x-axis
     * @param y How much to rotate on the y-axis
     * @param z How much to rotate on the z axis
     */
    void rotateMatrixEuler(ae::angle16_t x, ae::angle16_t y, ae::angle16_t z);

    /**
     * @brief Rotates the current matrix by the given quaternion values
     *
     * @param x The x value
     * @param y The y value
     * @param z The z value
     * @param w The w value
     */
    void rotateMatrixQuaternion(int16_t x, int16_t y, int16_t z, int16_t w);

    /**
     * @brief Scales the current matrix to the given size
     *
     * @param scale How much to scale by
     */
    void scaleMatrix(ae::q20_12_t scale);

    /**
     * @brief Pushes a new matrix
     */
    void pushMatrix();

    /**
     * @brief Pops the current matrix
     */
    void popMatrix();

    /**
     * @brief Sets glMatrixMode to GL_MODELVIEW.
     * @note This function sometimes helps to fix issues with models not rendering
     */
    void setMatrixModeModelView();

    /**
     * @brief Deletes a texture from the GPU and resets its ID.
     * @param texture The ID of the texture to delete. This will be set to -1 after deletion.
     */
    void deleteTexture(int& texture);

    /**
     * @brief Interpolates a position keyframe from a given list of position keyframes at a specific frame.
     *
     * @param keys List of Position Keys to sample from
     * @param frame The current frame to sample at
     * @return PositionKey The interpolated position key at the given frame
     */
    PositionKey samplePosition(const std::pmr::vector<PositionKey>& keys, int16_t frame) const;

    /**
     * @brief Interpolates a rotation keyframe from a given list of rotation keyframes at a specific frame.
     *
     * @param keys List of Quaternion Keys to sample from
     * @param frame The current frame to sample at
     * @return QuaternionKey The interpolated rotation key at the given frame
     */
    QuaternionKey sampleQuaternion(const std::pmr::vector<QuaternionKey>& keys, int16_t frame) const;

  private:
    friend class Singleton<RenderManager>;
    RenderManager() = default;

    static inline const ae::q20_12_t DEGREE_MODIFIER = ae::q20_12_t{1 << 15} / ae::q20_12_t{360};
    int activeTexture = -1;

    MathManager& math = MathManager::getInstance();
};
