#pragma once

typedef struct {
    int left, x, y, bank, width, valid;
} MMX2CameraFrame;

static inline int mmx2_camera_clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

static inline int mmx2_camera_target(int x, int width, int low, int high) {
    int left = x - (width - 160) / 2;
    if (high - low <= width) left = low - (width - (high - low)) / 2;
    else left = mmx2_camera_clamp(left, low, high - width);
    /* Room limits can advance before the native camera catches up. */
    return mmx2_camera_clamp(left, x + 160 - width, x);
}

static inline int mmx2_camera_advance(MMX2CameraFrame before,
                                     MMX2CameraFrame now, int target) {
    int dx = now.x - before.x, dy = now.y - before.y;
    if (!before.valid || !now.valid || now.width <= 160 ||
        before.width != now.width || before.bank != now.bank ||
        dx < -16 || dx > 16 || dy < -16 || dy > 16) return target;

    /* Follow native scrolling exactly. Ease only the extra re-centering from
     * changing room clamps, once per guest frame, never per presentation.
     * Eight pixels/frame settles a 32:9 doorway shift in about 22 frames. */
    int left = before.left + dx;
    left += mmx2_camera_clamp(target - left, -8, 8);
    return mmx2_camera_clamp(left, now.x + 160 - now.width, now.x);
}
