// The scene at Peach's castle (the opening of a new file, and the title that nobody touches) in a wide picture. Mario, Luigi and Bowser Jr.
// with Peach stop a little outside of the DS picture and wait there. A wide picture shows that place. So the wide pass draws them
// farther on until they are gone, and lets them come back at the speed they have when the game sets them off, so that they are where
// the game has them at that moment. Only the picture: the pass puts everything back.
#include "wide_title.h"
#include "ov009/common.h"
#include "ov009/title_menu.h"
#include "ov009/title_character.h"
#include "ov009/title_koopajr.h"
#include "ov009/peach.h"
#include "autoload_2/process_kinds.h"
#include "autoload_3/sleep_and_startup_state.h"
#include "main/remembered_game_state.h"

enum : s32 { PX = 1 << 12, EDGE = 0x18000, FAR = 160 * PX, BIG = 0x2000, OUT_OF_SIGHT = 64 * PX };
// How long the scene waits in the state before the one that sets them off again, and how fast they run then
enum : s32 { JR_WAITS = 80, JR_COMES = 0x2600, LUIGI_WAITS = 360, RUN = 0x2300 };

static s32 far_on(TitleRunner *r, const WorldObject *who) {
    const s32 x = who->mPos.x, turn = gElapsedFrames, moved = x - r->x;
    if (r->id != who->mId || turn < r->turn - 30 || moved > 24 * PX || moved < -24 * PX) *r = {who->mId, x, turn, turn, 0, 0, -1};
    else if (turn != r->turn) {
        if (moved != 0) r->way = moved < 0 ? -1 : 1, r->stopped = turn;
        r->x = x, r->turn = turn;
    }
    if (r->way == 0 || turn <= r->stopped || (r->way < 0 ? x > -EDGE : x < 256 * PX + EDGE)) return 0;
    const s32 on = (turn - r->stopped) * RUN;
    return r->way * (on < FAR ? on : FAR);
}

// Where he is on his way back: `left` steps before the game sets him off
static BOOL comes(s32 left, s32 speed, s32 *off) {
    if (left < 0 || left * speed >= FAR) return FALSE;
    *off = -left * speed;
    return TRUE;
}

static s32 jr_off(TitleRunner *runner, const TitleKoopajr *jr) {
    TitleRunner *r = &runner[2];
    if (r->id == jr->mId && r->offTurn == gElapsedFrames) return r->off;  // one of the two is drawn already, and he stands there now
    s32 off = far_on(r, jr);
    if (jr->mStateNumber == TITLE_KOOPAJR_STATE_HOLD_MOVE_RIGHT && jr->mCreator->mState == TITLE_SEQUENCE_WINDOW_DISABLED - 1)
        comes(JR_WAITS - jr->mCreator->mStateFrames, JR_COMES, &off);
    r->off = off, r->offTurn = gElapsedFrames;
    return off;
}

extern "C" void title_go_on(Process *owner, TitleRunner *runner) {
    if (owner->mKindNumber == PROCESS_KIND_TITLE_KOOPAJR) {
        TitleKoopajr *jr = (TitleKoopajr *) owner;
        jr->mPos.x += jr_off(runner, jr);
    } else if (owner->mKindNumber == PROCESS_KIND_PEACH) {
        Peach *peach = (Peach *) owner;
        const TitleKoopajr *jr = peach->mCreator->mKoopajr;
        if (jr != NULL && jr->mStateNumber >= TITLE_KOOPAJR_STATE_HOLD_MOVE_RIGHT && jr->mStateNumber < TITLE_KOOPAJR_STATE_ORBIT) peach->mPos.x += jr_off(runner, jr);
    } else if (owner->mKindNumber == PROCESS_KIND_TITLE_CHARACTER) {
        TitleCharacter *who = (TitleCharacter *) owner;
        TitleRunner *r = &runner[(who->mCreationParam & TITLE_CHARACTER_PARAM_MOVE_ON_CREATOR) != 0 ? 1 : 0];
        s32 off = far_on(r, who);
        const s32 state = who->mStateNumber;
        if (state == TITLE_CHARACTER_LUIGI_RIGHT_ON_CREATOR && who->mCreator->mState == TITLE_SEQUENCE_LUIGI_MOVING_RIGHT - 1)
            comes(LUIGI_WAITS - who->mCreator->mStateFrames, RUN, &off);
        // He gets small as soon as the DS does not show him any more. Not before he is gone here too
        const s32 x = who->mPos.x + off;
        if ((state == TITLE_CHARACTER_MOVE_RIGHT_FROM_EDGE || state == TITLE_CHARACTER_MOVE_RIGHT_ON_CREATOR || state == TITLE_CHARACTER_LUIGI_RIGHT_ON_CREATOR) &&
            r->way < 0 && x < -EDGE && x > -OUT_OF_SIGHT) {
            who->mScale.x = who->mScale.y = who->mScale.z = BIG;
            who->mModel.SetBodyRowIndex(1);
        }
        who->mPos.x = x;
    }
}
