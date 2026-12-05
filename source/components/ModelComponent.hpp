/**
 * @file ModelComponent.hpp
 * @brief Orchestrates rendering models from a 3D model file.
 *
 * @author Gregory Munro (ggmini)
 */

#pragma once
#include "components/ModelAnimatorComponent.hpp"
#include "components/MovementComponent.hpp"
#include "managers/RenderManager.hpp"
#include "types/aeTypes.hpp"

#include <aegis/component.hpp>
#include <memory>
#include <string>

class ModelComponent : public ae::Component
{
  public:
    static constexpr ae::ComponentTypeID TYPE_ID = static_cast<ae::ComponentTypeID>(ComponentType::Model);

    void init() override
    {
    }

    /**
     * @brief Sets active to false on component destruction
     */
    void destroy() override;

    /**
     * @brief Draws the mesh to the screen every frame.
     */
    void update(ae::q20_12_t /*dt*/) override;

    ae::ComponentTypeID getType() const override
    {
        return TYPE_ID;
    }

    /**
     * @brief Loads a mesh from a file into memory.
     * @param meshFilePath The path to the mesh file to load.
     * @param animated Whether the mesh is animated or static. Defaults to false.
     * @return true if the mesh was successfully loaded, false otherwise.
     * @note If the animated parameter does not match the actual mesh type, the function will return false and not load the mesh.
     */
    bool loadMesh(std::string* meshFilePath, bool animated = false);

    /**
     * @brief Draws the loaded mesh to the screen.
     */
    void drawModel();

    /**
     * @brief Set the pointer to the MovementComponent for this entity
     *
     * @param movementComponent The movement component to use for this entity.
     * @note This is built around the animated player model and is likely to be changed in the future. If there is no movement
     * component, the model will be drawn at the origin (0, 0, 0)
     */
    void setMovementComponent(MovementComponent* movementComponent);

    /**
     * @brief Get the Animator Component object
     *
     * @return ModelAnimatorComponent* The associated ModelAnimatorComponent
     */
    ModelAnimatorComponent* getAnimatorComponent();

  protected:
    void submitToManager() override
    {
    }

  private:
    std::unique_ptr<MDL3Model> model;
    std::unique_ptr<ModelAnimatorComponent> animator;

    RenderManager& render = RenderManager::getInstance();
    bool isAnimated = false;
    MathManager& math = MathManager::getInstance();
    MovementComponent* movement = nullptr;

    /**
     * @brief Loads a texture header from the file buffer into memory.
     * @param buffer The file buffer to read from.
     * @param tex The texture object to populate with the header data.
     * @return true if the header was successfully loaded, false otherwise.
     */
    bool loadTextureHeader(FILE* f, MDL3Texture& tex);
    /**
     * @brief Loads an embedded texture from the file buffer and uploads it to the GPU.
     * @param buffer The file buffer to read from.
     * @param tex The texture object to populate with the texture data.
     * @return true if the texture was successfully loaded and uploaded, false otherwise.
     *
     * @note The function allocates a 32-bit aligned buffer for the GPU upload and frees it after use.
     */
    bool loadTexture(FILE* f, MDL3Texture& tex);

    /**
     * @brief Builds the node hierarchy for the loaded model, establishing parent-child relationships between nodes.
     *
     * @param model The model for which to build the node hierarchy.
     */
    inline void buildNodeHierarchy(MDL3Model& model);

    /// @brief Draws the model to the screen without any animation
    void drawModelStatic();
    /// @brief Draws the model to the screen with animations
    void drawModelAnimated();

    /**
     * @brief Recursively draws a node and its children, applying transformations from the nodes and their animations.
     *
     * @param nodeIndex The node to render
     */
    void drawNodeRecursive(uint8_t nodeIndex);
};
