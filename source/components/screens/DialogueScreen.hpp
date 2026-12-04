#pragma once
#include "components/GraphicsComponent.hpp"
#include "components/screens/UIScreen.hpp"
#include "data/spriteDb.hpp"
#include "uiAnimation/UIAnimator.hpp"

#include <entt/entt.hpp>

#include <etl/array.h>
#include <etl/span.h>
#include <nds.h>

class DialogueScreen : public UIScreen
{
  public:
    static void create();
    static void destroy();
    static DialogueScreen* getInstance();

    void load();
    void unload();
    void triggerAction(UIAction action) override;
    void renderSprites() override;

    // load all busts into ram
    void loadBusts(etl::array<etl::span<SpritePayload>, 10>* bustPayloads);

    // render the specified bust onto the screen
    void renderBust(etl::span<SpritePayload>& bustPayload);
    void showAnimated();
    void hideAnimated();
    void updateAnimation();
    bool isAnimating() const;

  private:
    DialogueScreen() : UIScreen(false) {};
    ~DialogueScreen() {};
    static DialogueScreen* instance;

    // load a specific bust SpritePayload into ram. Helper for loadBusts()
    void loadBust(etl::span<SpritePayload>& bustPayload);

    // unload a specific bust SpritePayload. Helper for unload()
    void unloadBust(etl::span<SpritePayload>& bustPayload);

    etl::array<etl::span<SpritePayload>, 10>* bustPayloads = nullptr;
    etl::span<SpritePayload>* prevBust = nullptr;
    int bustPaletteId = 1;

    std::string spritePath = "graphics/Dialogue/sprites/";

    // palettes
    void* palette0 = nullptr;
    void* palette1 = nullptr;

    int spriteId = 0;
    int panelOffset = 40;
    int bustOffsetX = 0;
    etl::span<SpritePayload>* activeBust = nullptr;
    UIAnimator panelAnimator;
    UIAnimator bustAnimator;
    UIAnimationHandle panelAnimation;
    UIAnimationHandle bustAnimation;

    void updateBustPositions();

    entt::entity dialogue = entt::null;
    GraphicsComponent* graphics = nullptr;

    // ---
    // sprite setup

    // blueBlock sprites
    Sprite blueBlockSprite = {SpriteSize_32x16, SpriteColorFormat_16Color, 0};
    GraphicAsset blueBlockGraphic = {};

    SpriteRenderState srs0 = {blueBlockSprite, 0, 133, 2};
    SpritePayload sp0 = {
        srs0, spritePath, blueBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::BLUE_BLOCK};

    SpriteRenderState srs1 = {blueBlockSprite, 32, 133, 2};
    SpritePayload sp1 = {
        srs1, spritePath, blueBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::BLUE_BLOCK};

    SpriteRenderState srs2 = {blueBlockSprite, 64, 133, 2};
    SpritePayload sp2 = {
        srs2, spritePath, blueBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::BLUE_BLOCK};

    SpriteRenderState srs3 = {blueBlockSprite, 96, 133, 2};
    SpritePayload sp3 = {
        srs3, spritePath, blueBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::BLUE_BLOCK};

    SpriteRenderState srs4 = {blueBlockSprite, 128, 133, 2};
    SpritePayload sp4 = {
        srs4, spritePath, blueBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::BLUE_BLOCK};

    SpriteRenderState srs5 = {blueBlockSprite, 160, 133, 2};
    SpritePayload sp5 = {
        srs5, spritePath, blueBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::BLUE_BLOCK};

    SpriteRenderState srs6 = {blueBlockSprite, 192, 133, 2};
    SpritePayload sp6 = {
        srs6, spritePath, blueBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::BLUE_BLOCK};

    SpriteRenderState srs7 = {blueBlockSprite, 224, 133, 2};
    SpritePayload sp7 = {
        srs7, spritePath, blueBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::BLUE_BLOCK};

    // corner sprites
    Sprite cornerSprite = {SpriteSize_32x16, SpriteColorFormat_16Color, 0};
    GraphicAsset cornerGraphic = {};

    SpriteRenderState srs8 = {cornerSprite, 224, 149};
    SpritePayload sp8 = {srs8, spritePath, cornerGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::CORNER};

    SpriteRenderState srs9 = {cornerSprite, 0, 149, 1, -1, true, false};
    SpritePayload sp9 = {srs9, spritePath, cornerGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::CORNER};

    SpriteRenderState srs10 = {cornerSprite, 0, 176, 1, -1, true, true};
    SpritePayload sp10 = {srs10, spritePath, cornerGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::CORNER};

    SpriteRenderState srs11 = {cornerSprite, 224, 176, 1, -1, false, true};
    SpritePayload sp11 = {srs11, spritePath, cornerGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::CORNER};

    // edge sprites
    Sprite edgeSprite = {SpriteSize_32x16, SpriteColorFormat_16Color, 0};
    GraphicAsset edgeGraphic = {};

    SpriteRenderState srs12 = {edgeSprite, 32, 149};
    SpritePayload sp12 = {srs12, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs13 = {edgeSprite, 64, 149};
    SpritePayload sp13 = {srs13, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs14 = {edgeSprite, 96, 149};
    SpritePayload sp14 = {srs14, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs15 = {edgeSprite, 128, 149};
    SpritePayload sp15 = {srs15, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs16 = {edgeSprite, 160, 149};
    SpritePayload sp16 = {srs16, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs17 = {edgeSprite, 192, 149};
    SpritePayload sp17 = {srs17, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs18 = {edgeSprite, 32, 176, 1, -1, false, true};
    SpritePayload sp18 = {srs18, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs19 = {edgeSprite, 64, 176, 1, -1, false, true};
    SpritePayload sp19 = {srs19, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs20 = {edgeSprite, 96, 176, 1, -1, false, true};
    SpritePayload sp20 = {srs20, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs21 = {edgeSprite, 128, 176, 1, -1, false, true};
    SpritePayload sp21 = {srs21, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs22 = {edgeSprite, 160, 176, 1, -1, false, true};
    SpritePayload sp22 = {srs22, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs23 = {edgeSprite, 192, 176, 1, -1, false, true};
    SpritePayload sp23 = {srs23, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs24 = {edgeSprite, -8, 165, 1, 1};
    SpritePayload sp24 = {srs24, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    SpriteRenderState srs25 = {edgeSprite, 231, 165, 1, 2};
    SpritePayload sp25 = {srs25, spritePath, edgeGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::EDGE};

    // whiteBlock sprites
    Sprite whiteBlockSprite = {SpriteSize_32x16, SpriteColorFormat_16Color, 0};
    GraphicAsset whiteBlockGraphic = {};

    SpriteRenderState srs26 = {whiteBlockSprite, 0, 165};
    SpritePayload sp26 = {
        srs26, spritePath, whiteBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::WHITE_BLOCK};

    SpriteRenderState srs27 = {whiteBlockSprite, 32, 165};
    SpritePayload sp27 = {
        srs27, spritePath, whiteBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::WHITE_BLOCK};

    SpriteRenderState srs28 = {whiteBlockSprite, 64, 165};
    SpritePayload sp28 = {
        srs28, spritePath, whiteBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::WHITE_BLOCK};

    SpriteRenderState srs29 = {whiteBlockSprite, 96, 165};
    SpritePayload sp29 = {
        srs29, spritePath, whiteBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::WHITE_BLOCK};

    SpriteRenderState srs30 = {whiteBlockSprite, 128, 165};
    SpritePayload sp30 = {
        srs30, spritePath, whiteBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::WHITE_BLOCK};

    SpriteRenderState srs31 = {whiteBlockSprite, 160, 165};
    SpritePayload sp31 = {
        srs31, spritePath, whiteBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::WHITE_BLOCK};

    SpriteRenderState srs32 = {whiteBlockSprite, 192, 165};
    SpritePayload sp32 = {
        srs32, spritePath, whiteBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::WHITE_BLOCK};

    SpriteRenderState srs33 = {whiteBlockSprite, 224, 165};
    SpritePayload sp33 = {
        srs33, spritePath, whiteBlockGraphic, (int)SpriteType::DIALOGUE, (int)DialogueSprite::WHITE_BLOCK};

    // sprite transforms
    SpriteTransform st0 = {degreesToAngle(90), intToFixed(1, 8), intToFixed(1, 8)};
    SpriteTransform st1 = {degreesToAngle(270), intToFixed(1, 8), intToFixed(1, 8)};

    // data groups
    etl::array<SpritePayload, 34> spritePayloads = {
        sp0,  sp1,  sp2,  sp3,  sp4,  sp5,  sp6,  sp7,  sp8,  sp9,  sp10, sp11, sp12, sp13, sp14, sp15, sp16,
        sp17, sp18, sp19, sp20, sp21, sp22, sp23, sp24, sp25, sp26, sp27, sp28, sp29, sp30, sp31, sp32, sp33};

    etl::array<SpriteTransform, 2> spriteTransforms = {st0, st1};
};
