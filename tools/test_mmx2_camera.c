#include "../mmx2_camera.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #test); exit(1); \
} } while (0)

static MMX2CameraFrame frame(int x, int width, int low, int high) {
    MMX2CameraFrame out={mmx2_camera_target(x,width,low,high),x,112,16,width,1};
    return out;
}

static void doorway(int width) {
    MMX2CameraFrame before=frame(672,width,0,832), now=before;
    int target=mmx2_camera_target(now.x,width,672,832), frames=0;
    CHECK(before.left != target);
    while(before.left != target) {
        now.left=mmx2_camera_advance(before,now,target);
        CHECK(abs(now.left-before.left)<=8);
        CHECK(now.left<=now.x && now.left+width>=now.x+160);
        before=now;
        CHECK(++frames<80);
    }
    CHECK(frames>1);
    /* Reopening the next area must settle smoothly in the other direction. */
    target=mmx2_camera_target(now.x,width,0,2240);
    frames=0;
    while(before.left!=target) {
        now.x+=2;
        target=mmx2_camera_target(now.x,width,0,2240);
        now.left=mmx2_camera_advance(before,now,target);
        CHECK(abs((now.left-before.left)-2)<=8);
        CHECK(now.left<=now.x && now.left+width>=now.x+160);
        before=now;
        CHECK(++frames<80);
    }
}

int main(void) {
    doorway(256); doorway(512); doorway(1024);
    MMX2CameraFrame before=frame(400,512,0,2240),now=frame(402,512,0,2240);
    CHECK(mmx2_camera_advance(before,now,now.left)==before.left+2);
    before=frame(672,160,0,832); now=frame(672,160,672,832);
    CHECK(mmx2_camera_advance(before,now,now.left)==672);
    /* Resize, new maps, teleport and recovery from a menu are immediate. */
    before=frame(672,512,0,832); now=frame(672,256,672,832);
    CHECK(mmx2_camera_advance(before,now,now.left)==now.left);
    now=frame(672,512,672,832); now.bank++;
    CHECK(mmx2_camera_advance(before,now,now.left)==now.left);
    now=frame(900,512,832,2240);
    CHECK(mmx2_camera_advance(before,now,now.left)==now.left);
    now=frame(672,512,672,832); before.valid=0;
    CHECK(mmx2_camera_advance(before,now,now.left)==now.left);
    /* Camera clamps can lead the camera by two pixels during forced scroll. */
    CHECK(mmx2_camera_target(635,160,637,832)==635);
    puts("MMX2 camera checks passed");
    return 0;
}
