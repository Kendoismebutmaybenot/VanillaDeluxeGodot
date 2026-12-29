// Players 3 and 4 of the campaign are Yellow Toad and Blue Toad, as in the later games. The DS game only has the brothers: a Toad is
// drawn with the bones of Mario or Luigi and moves exactly like them, his shape is our own (toad_shape.py).
//
// The Toad of the later games is a body of 0.6 (small: 0.693) times the size of Mario's with a head as large as before, and his bones
// go the same way in that size. So the bones are asked for twice: once as ever, because the game looks where hands and feet are,
// and once in his size for the picture. Nothing of the rules changes with that.
#include "coop.h"
#include "hw.h"
#include "types.h"
#include "ov011/character_model.h"
#include "ov011/slot_player_facing_power_acceleration.h"
#include "ov011/common.h"
#include "model_material_set.h"
#include "render_object_animation_objects.h"
#include "geometry_buffer_op_write.h"
#include "geometry_flush_and_node_opcodes.h"
#include "linked_list_ops.h"

int coop_toad_in_shell;  // slot_player.cpp: he is inside his shell, nothing of himself is seen

namespace {
#include "toad_shape.inl"

enum { NOTHING, BODY, HEAD, HEAD_DONE };
enum { OUTFIT_USUAL, OUTFIT_FIRE, FIXED = 8, IN_OUTFIT = 5, ALL = FIXED + 5 * IN_OUTFIT, HEAD_SCALE = 4 };  // the heads in toad_shape.inl are four times as small
const s32 kSize[2] = {0x99a, 0xb16};  // 0.6 and 0.693
const s32 kSizeMega = 0xb99, kHeadMega = 0xe3d;  // 0.725 and 0.89: as large as a house the usual one looks like a head without a body
const s32 kShell = 0xc00;                        // the shell of a brother hid the arms and reached into the ground

s32 grown(s32 scale) {      // 0 = as large as ever, 0x1000 = Mega. In between while he grows
    const s32 t = (scale - 0x1400) * 0x1000 / (0x3000 - 0x1400);
    return t < 0 ? 0 : t > 0x1000 ? 0x1000 : t;
}
s32 between(s32 a, s32 b, s32 t) { return a + ((b - a) * t >> 12); }

struct { s32 part, small, who, outfit, unscale; } sNow;

void op(u32 command, const void *words, u32 count) { NNS_G3dGeBufferOP_N(command, words, count); }
void op1(u32 command, u32 word) { op(command, &word, 1); }

void scale_by(s32 factor) {
    const s32 all[3] = {factor, factor, factor};
    op(0x1b, all, 3);
}

void send(const u32 *p, u32 count, bool on_bones) {
    const u32 *end = p + count;
    u32 colour = ~0u, bone = ~0u;
    op1(0x2a, 0);  // no picture, but a colour of hw_solid
    NNS_G3dGeFlushBuffer();
    hw_solid = &COLOURS[0][0];
    hw_paint |= HW_SOLID;
    while (p < end) {
        const u32 c = *p & 255, corners = *p >> 8;
        p++;
        if (c != colour) op1(0x2b, sNow.who * ALL + (c < FIXED ? c : c + sNow.outfit * IN_OUTFIT));
        colour = c;
        op1(0x40, 2);
        for (u32 i = 0; i < corners; i++, p += 3) {
            if (on_bones && (p[1] >> 16 & 31) != bone) op1(0x14, bone = p[1] >> 16 & 31);  // every bone keeps its matrix under its own number
            op1(0x22, p[1] >> 24);     // his shadow, in the place of a picture's: hd_piece.gdshaderinc reads it
            op1(0x21, p[2]);
            const u32 place[2] = {p[0], p[1] & 0xffff};
            op(0x23, place, 2);
        }
        op(0x41, 0, 0);
    }
    NNS_G3dGeFlushBuffer();
    hw_paint &= ~HW_SOLID;
}
}  // namespace

// The game is about to send a shape of a model, its material is set
extern "C" int coop_toad_shape(void) {
    if (sNow.part == NOTHING) return 0;
    if (sNow.part == BODY) {
        if (sNow.small) send(SMALL_BODY, sizeof SMALL_BODY / 4, true);
        else send(BIG_BODY, sizeof BIG_BODY / 4, true);
    } else if (sNow.part == HEAD) {
        scale_by(HEAD_SCALE * sNow.unscale);  // the game has set the scale of its own corners already
        if (sNow.small) send(SMALL_HEAD, sizeof SMALL_HEAD / 4, false);
        else send(BIG_HEAD, sizeof BIG_HEAD / 4, false);
        sNow.part = HEAD_DONE;  // a head of the game has several shapes
    }
    return 1;
}

// In place of the second half of CharacterModel::Draw: materials, colours and movements are set
void coop_toad_draw(CharacterModel *model, Vector *scale, u32 paletteRow, BOOL hidden, u32 diffuse, u32 ambient, BOOL shine) {
    ModelRender *body = model->mModelSets[model->mBodyIndex].mBodyModel;
    ModelRender *part = model->mModelSets[model->mBodyIndex].mPartModels[model->mPartIndex];
    const u32 flags = body->mRenderObject.mFlag;
    const s32 mega = grown(scale->x);
    const s32 size = between(kSize[model->mBodyIndex], kSizeMega, mega), back = (0x1000 << 12) / size;

    NNS_G3dGeFlushBuffer();
    hw_quiet = 1;
    body->mRenderObject.mFlag |= 4;
    body->DrawWithScale(scale);
    model->RefreshNodeMatrices();
    NNS_G3dGeFlushBuffer();
    hw_quiet = 0;
    body->mRenderObject.mFlag = flags;

    sNow.small = model->mBodyIndex;
    sNow.who = (hw_paint & 3) - 1;
    sNow.outfit = OUTFIT_USUAL;
    if (paletteRow == 1) sNow.outfit = OUTFIT_FIRE + (hw_paint >> 2 & 3);
    if (shine) {
        model->SetBodyPolygonModeTwo(body);
        model->SetPartPolygonModeTwo(part);
    }
    Vector own(MUL_FIXED12_ROUNDED(scale->x, size), MUL_FIXED12_ROUNDED(scale->y, size), MUL_FIXED12_ROUNDED(scale->z, size));
    sNow.part = BODY;
    body->DrawWithScale(&own);
    sNow.part = NOTHING;
    op1(0x14, 8), op1(0x13, 30);  // where the shell hangs
    op1(0x14, 0), op1(0x13, 29);

    // The head is as large as the brothers', and hangs on its bone without the place Luigi's has in his own model
    body->TryRestoreNodeMatrix(15);
    scale_by(MUL_FIXED12_ROUNDED(back, between(0x1000, kHeadMega, mega)));
    const NNSG3dResDict *nodes = part->GetNodeDict();
    const NNSG3dResDictEntryHeader *entry = PTR_AT(NNSG3dResDictEntryHeader, nodes, nodes->mOfsEntry);
    const u16 *record = PTR_AT(u16, nodes, entry->mUnk_04);
    if ((*record & 1) == 0) {
        const s32 *place = (const s32 *) (record + 2);
        const s32 less[3] = {-place[0], -place[1], -place[2]};
        op(0x1c, less, 3);
    }
    sNow.unscale = part->mModelResource->mInfo.mInvPosScale;
    sNow.part = HEAD;
    if (!shine && model->mPartIndex < 2) {
        model->mPartAnimationObject->mFrame = model->mPartFrameCounter.mFramePosition;
        NNS_G3dRenderObjAddAnmObj(&part->mRenderObject, model->mPartAnimationObject);
        part->DrawWithoutTransformSetup();
        NNS_G3dRenderObjRemoveAnmObj(&part->mRenderObject, model->mPartAnimationObject);
    } else {
        part->DrawWithoutTransformSetup();
    }
    sNow.part = NOTHING;
    if (shine) {
        model->SetBodyPolygonModeZero(body);
        model->SetPartPolygonModeZero(part);
    }
    if ((u8) (model->mDrawFlags & CHARACTER_MODEL_DRAW_FLAG_SHELL) != 0) {
        op1(0x14, 30);
        scale_by(MUL_FIXED12_ROUNDED(back, coop_toad_in_shell ? 0x1000 : kShell));  // lying alone it is as large as the rules have it
        model->mShellModel.Draw(hidden, paletteRow, diffuse, ambient, shine);
    }
}
