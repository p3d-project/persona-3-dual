#include "ModelComponent.hpp"
#include "core/logger.hpp"

constexpr ae::angle16_t DEGREES_180 = 16384;

void ModelComponent::update(ae::q20_12_t dt)
{
    // TODO: there should be a better solution than this
    if (isAnimated)
    {
        animator->update(dt);
    }
    drawModel();
}

void ModelComponent::destroy()
{
    active = false;

    if (animator)
    {
        animator->destroy();
        animator.reset();
    }

    if (model)
    {
        for (MDL3Texture& tex : model->textures)
        {
            if (tex.textureID != -1)
            {
                render.deleteTexture(tex.textureID);
            }
        }

        model.reset();
    }
}

bool ModelComponent::loadTextureHeader(FILE* f, MDL3Texture& tex)
{
    RawTextureHeader raw;

    if (fread(&raw, sizeof(RawTextureHeader), 1, f) != 1)
    {
        return false;
    }

    tex.width = raw.width;
    tex.height = raw.height;
    tex.isRGBA = raw.isRGBA;

    memcpy(tex.name, raw.name, 64);
    tex.name[64] = '\0'; // Ensure null-termination

    // Trim trailing spaces and nulls
    size_t len = strlen(tex.name);
    while (len > 0 && (tex.name[len - 1] == '\0' || tex.name[len - 1] == ' ' || tex.name[len - 1] == '\r'))
    {
        tex.name[--len] = '\0';
    }

    return true;
}

bool ModelComponent::loadTexture(FILE* f, MDL3Texture& tex)
{
    char imgName[32];
    uint32_t byteLength = 0;

    if (fread(imgName, 1, 32, f) != 32 || fread(&byteLength, sizeof(uint32_t), 1, f) != 1)
    {
        return false;
    }
    if (byteLength == 0)
    {
        return false;
    }

    // Allocate 32-bit aligned buffer for DS DMA GPU uploads
    size_t alignedWords = (static_cast<size_t>(byteLength) + 3) / 4;
    uint32_t* alignedBuffer = static_cast<uint32_t*>(malloc(alignedWords * 4));
    if (!alignedBuffer)
    {
        logMessage(LogSeverity::ERROR, "Failed to allocate aligned buffer for texture");
        return false;
    }

    if (fread(alignedBuffer, 1, byteLength, f) != static_cast<size_t>(byteLength))
    {
        free(alignedBuffer);
        return false;
    }

    // Explicitly delete old VRAM textures if previously allocated
    if (tex.textureID != -1)
    {
        render.deleteTexture(tex.textureID);
    }

    GL_TEXTURE_TYPE_ENUM texType = tex.isRGBA ? GL_RGBA : GL_RGB16;
    if (!render.uploadTexture(tex.textureID,
                              texType,
                              tex.width,
                              tex.height,
                              TEXGEN_TEXCOORD | GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T,
                              alignedBuffer))
    {
        free(alignedBuffer);
        return false;
    }
    free(alignedBuffer);
    return true;
}

inline void ModelComponent::buildNodeHierarchy(MDL3Model& model)
{
    model.roots.clear();
    for (Node& node : model.nodes)
    {
        node.children.clear();
    }

    const int8_t nodeCount = static_cast<int8_t>(model.nodes.size());
    for (int8_t i = 0; i < nodeCount; ++i)
    {
        int8_t pid = model.nodes[i].pid;
        if (pid >= 0 && pid < nodeCount && pid != i)
        {
            model.nodes[pid].children.push_back(i); // Add this node as a child of its parent
        }
        else
        {
            model.roots.push_back(i); // Has no pid -> must be root
        }
    }
}

bool ModelComponent::loadMesh(std::string* meshFilePath, bool animated)
{
    if (active)
    {
        logMessage(LogSeverity::WARNING, "Mesh loading aborted. A mesh has already been loaded");
        return false;
    }

    if (meshFilePath == nullptr)
    {
        logMessage(LogSeverity::WARNING, "Called with null meshFilePath");
        return false;
    }

    FILE* f = fopen(meshFilePath->c_str(), "rb");
    if (!f)
    {
        logMessage(LogSeverity::ERROR, "Failed to open mesh file: " + *meshFilePath);
        return false;
    }

    model = std::make_unique<MDL3Model>();
    RawModelHeader rawHeader;

    if (fread(&rawHeader, sizeof(RawModelHeader), 1, f) != 1)
    {
        logMessage(LogSeverity::ERROR, "Failed to read mesh header from: " + *meshFilePath);
        model.reset();
        fclose(f);
        return false;
    }

    if (memcmp(rawHeader.magic, "MDL3", 4) != 0)
    {
        logMessage(LogSeverity::ERROR, "Invalid MDL3 magic header in mesh file: " + *meshFilePath);
        fclose(f);
        model.reset();
        return false;
    }

    model->nodeCount = rawHeader.nodeCount;
    model->texCount = rawHeader.texCount;
    model->scale = ae::q20_12_t::from_raw_value(rawHeader.scale);

    if (model->texCount > MAX_TEXTURE_COUNT)
    {
        fclose(f);
        model.reset();
        logMessage(LogSeverity::ERROR,
                   "Mesh file has too many textures: " + std::to_string(model->texCount) + " in: " + *meshFilePath);
        return false;
    }

    if (model->nodeCount > MAX_NODES)
    {
        fclose(f);
        model.reset();
        logMessage(LogSeverity::ERROR,
                   "Mesh file has too many nodes: " + std::to_string(model->nodeCount) + " in: " + *meshFilePath);
        return false;
    }

    if (model->texCount > MAX_TEXTURE_COUNT)
    {
        fclose(f);
        model.reset();
        logMessage(LogSeverity::ERROR,
                   "Mesh file has too many textures: " + std::to_string(model->texCount) + " in: " + *meshFilePath);
        return false;
    }

    if (model->nodeCount > MAX_NODES)
    {
        fclose(f);
        model.reset();
        logMessage(LogSeverity::ERROR,
                   "Mesh file has too many nodes: " + std::to_string(model->nodeCount) + " in: " + *meshFilePath);
        return false;
    }

    if (animated && rawHeader.animCount == 0)
    {
        fclose(f);
        model.reset();
        logMessage(LogSeverity::ERROR, "Mesh file has no animations but animated mesh was requested: " + *meshFilePath);
        return false; // Requested animated mesh, but file has no animations
    }
    else if (!animated && rawHeader.animCount > 0)
    {
        fclose(f);
        model.reset();
        logMessage(LogSeverity::ERROR, "Mesh file has animations but static mesh was requested: " + *meshFilePath);
        return false; // Requested static mesh, but file has animations
    }

    // Read Texture Headers
    model->textures.resize(model->texCount);
    for (uint32_t i = 0; i < model->texCount; ++i)
    {
        if (!loadTextureHeader(f, model->textures[i]))
        {
            fclose(f);
            model.reset();
            logMessage(LogSeverity::ERROR, "Failed to read texture header from: " + *meshFilePath);
            return false;
        }
    }

    // Read in Nodes
    model->nodes.clear();
    for (uint32_t i = 0; i < model->nodeCount; ++i)
    {
        RawNodeHeader rawNode;

        if (fread(&rawNode, sizeof(RawNodeHeader), 1, f) != 1)
        {
            fclose(f);
            model.reset();
            logMessage(LogSeverity::ERROR, "Failed to read node header from: " + *meshFilePath);
            return false;
        }

        Node& node = model->nodes.emplace_back();
        node.pid = rawNode.pid;
        if (rawNode.subListCount > MAX_SUBLIST_COUNT)
        {
            fclose(f);
            model.reset();
            logMessage(LogSeverity::ERROR,
                       "Node " + std::to_string(i) + " has too many sublists: " + std::to_string(rawNode.subListCount));
            return false;
        }

        for (uint32_t j = 0; j < rawNode.subListCount; ++j)
        {
            SubList_N sl;
            if (fread(&sl.texSlot, sizeof(int32_t), 1, f) != 1 || fread(&sl.dlSize, sizeof(uint32_t), 1, f) != 1)
            {
                fclose(f);
                model.reset();
                logMessage(LogSeverity::ERROR, "Failed to read sub-list header from: " + *meshFilePath);
                return false;
            }

            if (sl.dlSize > 0)
            {
                sl.displayList = std::make_unique_for_overwrite<uint32_t[]>(sl.dlSize + 1);
                sl.displayList[0] = sl.dlSize;
                if (fread(&sl.displayList[1], sizeof(std::uint32_t), sl.dlSize, f) != static_cast<size_t>(sl.dlSize))
                {
                    fclose(f);
                    model.reset();
                    logMessage(LogSeverity::ERROR,
                               "Failed to read node " + std::to_string(i) + "'s sublist " + std::to_string(j) +
                                   " from: " + *meshFilePath);
                    return false;
                }
            }
            node.subLists.push_back(std::move(sl));
        }
    }

    for (Node& node : model->nodes)
    {
        std::sort(node.subLists.begin(),
                  node.subLists.end(),
                  [](const SubList_N& a, const SubList_N& b) { return a.texSlot < b.texSlot; });
    }

    // Skip animation data on static meshes
    if (animated)
    {
        animator = std::make_unique<ModelAnimatorComponent>();
        if (!animator->loadAnimations(f, rawHeader.animCount))
        {
            fclose(f);
            model.reset();
            animator.reset();
            return false;
        }
    }

    // Textures
    for (uint32_t i = 0; i < model->texCount; ++i)
    {
        if (!loadTexture(f, model->textures[i]))
        {
            fclose(f);
            model.reset();
            logMessage(LogSeverity::ERROR, "Failed to read texture " + std::to_string(i) + " from: " + *meshFilePath);
            return false;
        }
    }
    fclose(f);
    active = true;
    isAnimated = animated;
    buildNodeHierarchy(*model);
    return true;
}

void ModelComponent::setMovementComponent(MovementComponent* movementComponent)
{
    movement = movementComponent;
}

ModelAnimatorComponent* ModelComponent::getAnimatorComponent()
{
    return animator.get();
}

void ModelComponent::drawModel()
{
    if (isAnimated)
    {
        drawModelAnimated();
    }
    else
    {
        drawModelStatic();
    }
}

void ModelComponent::drawModelStatic()
{
    if (!model)
    {
        return;
    }
    if (movement)
    {
        CharacterPosition charPos = movement->isCharacterAt();
        uint32_t facingAngle = math.degreesToCyclicAngle(charPos.facingAngle);
        render.renderModelComponent(*model, charPos.x, charPos.y, charPos.z, 0, facingAngle, 0, model->scale);
    }
    else
    {
        render.renderModelComponent(*model, model->scale);
    }
}

void ModelComponent::drawNodeRecursive(uint8_t nodeIndex)
{
    const auto& node = model->nodes[nodeIndex];
    render.pushMatrix();
    animator->applyTransformationForNode(nodeIndex);
    render.renderModelNode(node, model->textures);
    for (uint8_t childIndex : node.children)
    {
        drawNodeRecursive(childIndex);
    }
    render.popMatrix();
}

void ModelComponent::drawModelAnimated()
{
    if (!model)
    {
        return;
    }
    render.setMatrixModeModelView(); // GL_MODELVIEW is required to render the model
    render.pushMatrix();
    if (movement)
    {
        CharacterPosition charPos = movement->isCharacterAt();
        ae::angle16_t facingAngle = math.degreesToCyclicAngle(charPos.facingAngle) + DEGREES_180;
        render.translateMatrix(charPos.x.raw_value(), charPos.y.raw_value(), charPos.z.raw_value());
        render.rotateMatrixEuler(ae::angle16_t{0}, facingAngle, ae::angle16_t{0});
    }
    render.scaleMatrix(model->scale);
    for (uint8_t rootIndex : model->roots)
    {
        drawNodeRecursive(rootIndex);
    }
    render.popMatrix();
}
