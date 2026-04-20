/*
=============================================================================
   3D SHOOTING GALLERY - ENHANCED ACADEMIC VERSION
   Full GLUT / OpenGL Implementation
=============================================================================
   ACADEMIC OBJECTIVES COVERED:
   1. Graphics Algorithms:
      - DDA Line Algorithm         (drawLineDDA)
      - Bresenham Line Algorithm   (drawLineBresenham)
      - Midpoint Circle Algorithm  (drawCircleMidpoint)

   2. 2D Transformations (applied in HUD & overlays):
      - Translation  (applyTranslation)
      - Rotation     (applyRotation)
      - Scaling      (applyScaling)
      - Reflection   (applyReflection)
      - Shear        (applyShear)

   3. Animated OpenGL Scene:
      - 3D room with dynamic targets, particles, bullets
      - Camera rotation, bobbing, muzzle flash
      - Animated HUD panels and overlays

   4. Modular Programming & Real-time Rendering:
      - Clearly separated modules (algorithms, transforms, HUD, 3D world)
      - 60fps+ idle loop, double-buffered rendering

=============================================================================
   BUILD (CodeBlocks / Windows):
   Linker: -lglut32 -lopengl32 -lglu32
   Requires: glut32.dll in C:\Windows\System32\

   CONTROLS:
     Mouse Move  - Aim
     Left Click  - Shoot
     R           - Reload
     P           - Pause
     ESC         - Quit
     CLICK       - Start from menu

   TARGET SCORING:
     Red    = 10 pts  (large, slow)
     Yellow = 25 pts  (medium, medium speed)
     Blue   = 50 pts  (small, fast)
     Green  = 75 pts  (tiny, erratic) -- NEW
     Purple = 100 pts (ghost, flickers) -- NEW
=============================================================================
*/

#ifdef _WIN32
    #include <windows.h>
#endif

#include <GL/glut.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>

/* =========================================================================
   CONSTANTS
   ========================================================================= */
#define WINDOW_W        1100
#define WINDOW_H        680
#define PI              3.14159265f
#define DEG2RAD(d)      ((d)*PI/180.0f)

/* Game rules */
#define ROUND_TIME      45.0f
#define MAX_ROUNDS      3
#define STARTING_AMMO   30
#define RELOAD_TIME     1.6f

/* Scene limits */
#define MAX_TARGETS     15
#define MAX_BULLETS     35
#define MAX_PARTICLES   300
#define MAX_SPLATS      25
#define MAX_RINGS       20    /* decorative ring effects */

/* Target types */
#define TYPE_RED        0
#define TYPE_YELLOW     1
#define TYPE_BLUE       2
#define TYPE_GREEN      3    /* NEW: tiny erratic */
#define TYPE_PURPLE     4    /* NEW: ghost / flicker */

/* Game states */
#define STATE_MENU      0
#define STATE_PLAYING   1
#define STATE_PAUSED    2
#define STATE_RELOADING 3
#define STATE_ROUND_END 4
#define STATE_GAME_OVER 5

/* Combo */
#define COMBO_WINDOW    1.5f  /* seconds between hits to maintain combo */

/* =========================================================================
   MATH HELPERS
   ========================================================================= */
static float clampf(float v,float lo,float hi){ return v<lo?lo:v>hi?hi:v; }
static float randf(float lo,float hi){ return lo+(hi-lo)*((float)rand()/(float)RAND_MAX); }
static float lerpf(float a,float b,float t){ return a+(b-a)*t; }

typedef struct { float x,y,z; } Vec3;
static Vec3  v3(float x,float y,float z){ Vec3 r={x,y,z}; return r; }
static float v3dot(Vec3 a,Vec3 b){ return a.x*b.x+a.y*b.y+a.z*b.z; }
static Vec3  v3sub(Vec3 a,Vec3 b){ return v3(a.x-b.x,a.y-b.y,a.z-b.z); }

/* =========================================================================
   DATA STRUCTURES
   ========================================================================= */

typedef struct {
    Vec3  pos, vel;
    float life;
    int   alive;
} Bullet;

typedef struct {
    Vec3  pos, vel;
    float r,g,b,life,size;
    int   alive;
} Particle;

typedef struct {
    float sx,sy,r,g,b,life,radius;
    int   alive;
} Splat;

/* Ring expansion effect on hit */
typedef struct {
    float sx,sy,r,g,b,life,maxRadius;
    int   alive;
} Ring;

typedef struct {
    Vec3   pos, vel;
    float  bobPhase, bobSpeed;
    float  radius;
    float  r,g,b;
    int    type;
    int    points;
    float  flashTimer;
    float  spinAngle, spinSpeed;
    float  spawnAnim;
    int    alive;
    /* NEW fields */
    float  ghostAlpha;      /* for purple flicker */
    float  ghostTimer;
    float  erraticTimer;    /* for green zigzag */
} Target;

/* Floating score popup */
typedef struct {
    float  sx,sy;
    int    value;
    float  life;
    float  r,g,b;
    int    alive;
} ScorePopup;

#define MAX_POPUPS 30
ScorePopup g_popups[MAX_POPUPS];

/* =========================================================================
   GLOBALS
   ========================================================================= */

/* Camera */
float  g_yaw=0,g_pitch=0,g_mouseSens=0.18f;
int    g_warpGuard=0;

/* Camera bob (cosmetic) */
float  g_camBob=0;

/* Game state */
int    g_state     = STATE_MENU;
int    g_round     = 1;
int    g_score     = 0;
int    g_hiScore   = 0;
float  g_timeLeft  = ROUND_TIME;
int    g_ammo      = STARTING_AMMO;
float  g_reloadProg= 0;
int    g_shots     = 0;
int    g_hits      = 0;

/* Combo system */
int    g_combo     = 0;
float  g_comboTimer= 0;
int    g_maxCombo  = 0;

/* Objects */
Target   g_targets  [MAX_TARGETS];
Bullet   g_bullets  [MAX_BULLETS];
Particle g_particles[MAX_PARTICLES];
Splat    g_splats   [MAX_SPLATS];
Ring     g_rings    [MAX_RINGS];

/* Timing */
int   g_lastMs=0;
float g_dt=0,g_elapsed=0;

/* Muzzle flash */
float g_muzzleFlash=0;

/* Screen shake */
float g_shakeAmt=0;

/* =========================================================================
   ===================================================================
   MODULE 1: GRAPHICS ALGORITHMS
   ===================================================================
   ========================================================================= */

/*
 * DDA Line Drawing Algorithm
 * ---------------------------
 * Steps based on the larger delta, interpolates the other axis.
 * Used for: crosshair lines, HUD decorative borders
 */
void drawLineDDA(float x1,float y1,float x2,float y2)
{
    float dx = x2-x1, dy = y2-y1;
    float steps = (fabsf(dx) > fabsf(dy)) ? fabsf(dx) : fabsf(dy);
    if(steps == 0){ glBegin(GL_POINTS); glVertex2f(x1,y1); glEnd(); return; }
    float xi = dx/steps, yi = dy/steps;
    float x=x1, y=y1;
    glBegin(GL_POINTS);
    for(int i=0;i<=(int)steps;i++){
        glVertex2f(x,y);
        x+=xi; y+=yi;
    }
    glEnd();
}

/*
 * Bresenham Line Drawing Algorithm
 * ----------------------------------
 * Integer arithmetic only, no floating point per step.
 * Used for: ammo bar tick marks, score panel separators
 */
void drawLineBresenham(int x1,int y1,int x2,int y2)
{
    int dx = abs(x2-x1), dy = abs(y2-y1);
    int sx = (x1<x2)?1:-1, sy = (y1<y2)?1:-1;
    int err = dx-dy;
    glBegin(GL_POINTS);
    while(1){
        glVertex2i(x1,y1);
        if(x1==x2 && y1==y2) break;
        int e2=2*err;
        if(e2 > -dy){ err-=dy; x1+=sx; }
        if(e2 <  dx){ err+=dx; y1+=sy; }
    }
    glEnd();
}

/*
 * Midpoint Circle Algorithm
 * --------------------------
 * Plots 8-way symmetric points using midpoint error term.
 * Used for: target rings, radar display, decorative circles in HUD
 */
void drawCircleMidpoint(float cx,float cy,float rad)
{
    int x=0, y=(int)rad;
    int d=(int)(1-rad);
    glBegin(GL_POINTS);
    while(x<=y){
        glVertex2f(cx+x, cy+y); glVertex2f(cx-x, cy+y);
        glVertex2f(cx+x, cy-y); glVertex2f(cx-x, cy-y);
        glVertex2f(cx+y, cy+x); glVertex2f(cx-y, cy+x);
        glVertex2f(cx+y, cy-x); glVertex2f(cx-y, cy-x);
        if(d<0) d+=2*x+3;
        else{ d+=2*(x-y)+5; y--; }
        x++;
    }
    glEnd();
}

/* Filled circle using midpoint approach (for HUD discs) */
void drawFilledCircle(float cx,float cy,float rad,int segs)
{
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(cx,cy);
    for(int i=0;i<=segs;i++){
        float a=(float)i/segs*2*PI;
        glVertex2f(cx+cosf(a)*rad, cy+sinf(a)*rad);
    }
    glEnd();
}

/* =========================================================================
   ===================================================================
   MODULE 2: 2D TRANSFORMATIONS
   ===================================================================
   Applies OpenGL matrix-based 2D transforms in the orthographic pass.
   All transforms are demonstrated in HUD elements and overlay widgets.
   ========================================================================= */

/* Translation: move origin by (tx, ty) */
void applyTranslation(float tx, float ty)
{
    glTranslatef(tx, ty, 0);
}

/* Rotation: rotate by angle degrees around Z-axis */
void applyRotation(float angleDeg)
{
    glRotatef(angleDeg, 0, 0, 1);
}

/* Scaling: scale by (sx, sy) */
void applyScaling(float sx, float sy)
{
    glScalef(sx, sy, 1);
}

/* Reflection about Y-axis: scale X by -1 */
void applyReflectionY(void)
{
    glScalef(-1, 1, 1);
}

/* Reflection about X-axis: scale Y by -1 */
void applyReflectionX(void)
{
    glScalef(1, -1, 1);
}

/* Shear along X-axis: x' = x + shx*y */
void applyShearX(float shx)
{
    float m[16]={
        1,   0, 0, 0,
        shx, 1, 0, 0,
        0,   0, 1, 0,
        0,   0, 0, 1
    };
    glMultMatrixf(m);
}

/* Shear along Y-axis: y' = y + shy*x */
void applyShearY(float shy)
{
    float m[16]={
        1,   shy, 0, 0,
        0,   1,   0, 0,
        0,   0,   1, 0,
        0,   0,   0, 1
    };
    glMultMatrixf(m);
}

/* =========================================================================
   FORWARD DECLARATIONS
   ========================================================================= */
void gameStart(void);
void nextRound(void);
void spawnTarget(int i, int type);
void spawnBurst(Vec3 pos, float r, float g, float b, int count);
void addSplat(float sx,float sy,float r,float g,float b);
void addRing(float sx,float sy,float r,float g,float b);
void addPopup(float sx,float sy,int val,float r,float g,float b);
void shootRay(void);
void getRayDir(float *rx,float *ry,float *rz);
int  raySphere(Vec3 ro,Vec3 rd,Vec3 sc,float sr,float *t);

void begin2D(void);
void end2D(void);
void drawFilledRect(float x,float y,float w,float h);
void drawBorderRect(float x,float y,float w,float h,float thick);
void drawRoundedBar(float x,float y,float w,float h,float fill,float fr,float fg,float fb);
void putStr(float x,float y,const char*s,void*font);
void putStrCentered(float cy,const char*s,void*font);

void renderHUD(void);
void renderMenu(void);
void renderPauseScreen(void);
void renderRoundEndScreen(void);
void renderGameOverScreen(void);
void renderCrosshair(void);
void renderSplats(void);
void renderRings(void);
void renderPopups(void);
void renderAlgorithmDemo(void);   /* shows DDA/Bresenham/Midpoint labels */
void renderTransformDemo(void);   /* shows live transform widget */
void renderRadar(void);           /* mini-map using Midpoint circles */

void render3DWorld(void);
void drawGalleryRoom(void);
void drawTarget(Target *t);
void drawBullets(void);
void drawParticles(void);
void drawMuzzleFlash(void);

void update(void);
void updateTargets(void);
void updateBullets(void);
void updateParticles(void);
void updateSplats(void);
void updateRings(void);
void updatePopups(void);

/* =========================================================================
   SPAWN / INIT
   ========================================================================= */

void spawnTarget(int i, int type)
{
    Target *t = &g_targets[i];
    t->type      = type;
    t->alive     = 1;
    t->spawnAnim = 0;
    t->flashTimer= 0;
    t->spinAngle = randf(0,360);
    t->ghostAlpha= 1.0f;
    t->ghostTimer= 0;
    t->erraticTimer=0;

    float zNear=-7, zFar=-24;

    switch(type){
        case TYPE_RED:
            t->radius=0.75f; t->points=10;
            t->r=0.95f; t->g=0.22f; t->b=0.18f;
            t->spinSpeed=randf(20,50);  t->bobSpeed=randf(0.8f,1.4f);
            t->pos=v3(randf(-7,7),randf(-1,3.5f),randf(zFar,zNear+5));
            t->vel=v3(randf(-1.5f,1.5f),randf(-0.8f,0.8f),0);
            break;
        case TYPE_YELLOW:
            t->radius=0.52f; t->points=25;
            t->r=0.98f; t->g=0.88f; t->b=0.10f;
            t->spinSpeed=randf(50,90);  t->bobSpeed=randf(1.2f,2.0f);
            t->pos=v3(randf(-6,6),randf(-0.5f,3.8f),randf(zFar,zNear));
            t->vel=v3(randf(-2.5f,2.5f),randf(-1.2f,1.2f),0);
            break;
        case TYPE_BLUE:
            t->radius=0.35f; t->points=50;
            t->r=0.20f; t->g=0.55f; t->b=1.0f;
            t->spinSpeed=randf(100,160); t->bobSpeed=randf(2.0f,3.2f);
            t->pos=v3(randf(-5,5),randf(0,4),randf(zFar,zNear-3));
            t->vel=v3(randf(-3.5f,3.5f),randf(-2.0f,2.0f),0);
            break;
        case TYPE_GREEN:   /* NEW: tiny erratic zigzag */
            t->radius=0.22f; t->points=75;
            t->r=0.1f; t->g=1.0f; t->b=0.3f;
            t->spinSpeed=randf(180,260); t->bobSpeed=randf(3.0f,5.0f);
            t->pos=v3(randf(-4,4),randf(0,4),randf(zFar,zNear-5));
            t->vel=v3(randf(-5,5),randf(-3,3),0);
            break;
        case TYPE_PURPLE:  /* NEW: ghost flicker */
            t->radius=0.45f; t->points=100;
            t->r=0.75f; t->g=0.25f; t->b=1.0f;
            t->spinSpeed=randf(60,110); t->bobSpeed=randf(1.5f,2.5f);
            t->pos=v3(randf(-6,6),randf(0,4),randf(zFar,zNear));
            t->vel=v3(randf(-2,2),randf(-1,1),0);
            t->ghostAlpha=randf(0.3f,0.9f);
            break;
    }
    t->bobPhase=randf(0,2*PI);
}

void initTargets(void)
{
    /* 4 red, 3 yellow, 3 blue, 3 green, 2 purple */
    int idx=0;
    for(int i=0;i<4;i++) spawnTarget(idx++, TYPE_RED);
    for(int i=0;i<3;i++) spawnTarget(idx++, TYPE_YELLOW);
    for(int i=0;i<3;i++) spawnTarget(idx++, TYPE_BLUE);
    for(int i=0;i<3;i++) spawnTarget(idx++, TYPE_GREEN);
    for(int i=0;i<2;i++) spawnTarget(idx++, TYPE_PURPLE);
}

void gameStart(void)
{
    g_round=1; g_score=0; g_timeLeft=ROUND_TIME;
    g_ammo=STARTING_AMMO; g_shots=0; g_hits=0;
    g_reloadProg=0; g_muzzleFlash=0;
    g_combo=0; g_comboTimer=0; g_maxCombo=0;
    g_yaw=0; g_pitch=0; g_shakeAmt=0;

    for(int i=0;i<MAX_BULLETS;  i++) g_bullets[i].alive=0;
    for(int i=0;i<MAX_PARTICLES;i++) g_particles[i].alive=0;
    for(int i=0;i<MAX_SPLATS;   i++) g_splats[i].alive=0;
    for(int i=0;i<MAX_RINGS;    i++) g_rings[i].alive=0;
    for(int i=0;i<MAX_POPUPS;   i++) g_popups[i].alive=0;

    initTargets();
    g_state=STATE_PLAYING;
    glutSetCursor(GLUT_CURSOR_NONE);
}

void nextRound(void)
{
    g_round++; g_timeLeft=ROUND_TIME;
    g_ammo=STARTING_AMMO; g_reloadProg=0;
    g_combo=0; g_comboTimer=0;

    for(int i=0;i<MAX_BULLETS;  i++) g_bullets[i].alive=0;
    for(int i=0;i<MAX_PARTICLES;i++) g_particles[i].alive=0;
    for(int i=0;i<MAX_SPLATS;   i++) g_splats[i].alive=0;
    for(int i=0;i<MAX_RINGS;    i++) g_rings[i].alive=0;
    for(int i=0;i<MAX_POPUPS;   i++) g_popups[i].alive=0;

    initTargets();
    float spd=1.0f+(g_round-1)*0.4f;
    for(int i=0;i<MAX_TARGETS;i++){
        g_targets[i].vel.x*=spd;
        g_targets[i].vel.y*=spd;
    }
    g_state=STATE_PLAYING;
}

/* =========================================================================
   SPAWNING HELPERS
   ========================================================================= */

void spawnBurst(Vec3 pos,float r,float g,float b,int count)
{
    int s=0;
    for(int i=0;i<MAX_PARTICLES&&s<count;i++){
        if(g_particles[i].alive) continue;
        Particle *p=&g_particles[i];
        p->pos=pos;
        p->vel=v3(randf(-6,6),randf(-4,7),randf(-6,6));
        p->r=r; p->g=g; p->b=b;
        p->life=1.0f; p->size=randf(6,16); p->alive=1;
        s++;
    }
}

void addSplat(float sx,float sy,float r,float g,float b)
{
    for(int i=0;i<MAX_SPLATS;i++){
        if(g_splats[i].alive) continue;
        g_splats[i].sx=sx; g_splats[i].sy=sy;
        g_splats[i].r=r;   g_splats[i].g=g;   g_splats[i].b=b;
        g_splats[i].life=1.0f;
        g_splats[i].radius=randf(20,42);
        g_splats[i].alive=1;
        break;
    }
}

void addRing(float sx,float sy,float r,float g,float b)
{
    for(int i=0;i<MAX_RINGS;i++){
        if(g_rings[i].alive) continue;
        g_rings[i].sx=sx; g_rings[i].sy=sy;
        g_rings[i].r=r;   g_rings[i].g=g;   g_rings[i].b=b;
        g_rings[i].life=1.0f;
        g_rings[i].maxRadius=randf(60,110);
        g_rings[i].alive=1;
        break;
    }
}

void addPopup(float sx,float sy,int val,float r,float g,float b)
{
    for(int i=0;i<MAX_POPUPS;i++){
        if(g_popups[i].alive) continue;
        g_popups[i].sx=sx; g_popups[i].sy=sy;
        g_popups[i].value=val;
        g_popups[i].r=r; g_popups[i].g=g; g_popups[i].b=b;
        g_popups[i].life=1.0f;
        g_popups[i].alive=1;
        break;
    }
}

/* =========================================================================
   RAY CASTING
   ========================================================================= */

void getRayDir(float *rx,float *ry,float *rz)
{
    float yr=DEG2RAD(g_yaw), pr=DEG2RAD(g_pitch);
    *rx= cosf(pr)*sinf(yr);
    *ry= sinf(pr);
    *rz=-cosf(pr)*cosf(yr);
}

int raySphere(Vec3 ro,Vec3 rd,Vec3 sc,float sr,float *t)
{
    Vec3  oc=v3sub(ro,sc);
    float a=v3dot(rd,rd);
    float b=2*v3dot(oc,rd);
    float c=v3dot(oc,oc)-sr*sr;
    float d=b*b-4*a*c;
    if(d<0) return 0;
    float sq=sqrtf(d);
    float t0=(-b-sq)/(2*a), t1=(-b+sq)/(2*a);
    *t=(t0>0.05f)?t0:t1;
    return (*t>0.05f);
}

void shootRay(void)
{
    if(g_ammo<=0||g_state!=STATE_PLAYING) return;
    g_ammo--;
    g_shots++;
    g_muzzleFlash=1.0f;
    g_shakeAmt=0.8f;

    float rx,ry,rz;
    getRayDir(&rx,&ry,&rz);
    Vec3 ro=v3(0,0,0), rd=v3(rx,ry,rz);

    int bestIdx=-1; float bestDist=1e9f;
    for(int i=0;i<MAX_TARGETS;i++){
        if(!g_targets[i].alive) continue;
        /* Purple ghost: only hittable when alpha>0.5 */
        if(g_targets[i].type==TYPE_PURPLE && g_targets[i].ghostAlpha<0.5f) continue;
        float t;
        if(raySphere(ro,rd,g_targets[i].pos,g_targets[i].radius,&t))
            if(t<bestDist){ bestDist=t; bestIdx=i; }
    }

    if(bestIdx>=0){
        Target *tgt=&g_targets[bestIdx];

        /* Combo multiplier */
        g_combo++;
        g_comboTimer=COMBO_WINDOW;
        if(g_combo>g_maxCombo) g_maxCombo=g_combo;
        int mult = (g_combo>=8)?4:(g_combo>=5)?3:(g_combo>=3)?2:1;
        int pts  = tgt->points * mult;
        g_score += pts;
        g_hits++;

        spawnBurst(tgt->pos,tgt->r,tgt->g,tgt->b,28);

        /* 2D screen effects */
        addSplat(WINDOW_W/2.0f,WINDOW_H/2.0f,tgt->r,tgt->g,tgt->b);
        addRing (WINDOW_W/2.0f,WINDOW_H/2.0f,tgt->r,tgt->g,tgt->b);
        addPopup(WINDOW_W/2.0f+randf(-60,60),
                 WINDOW_H/2.0f+randf(20,80),
                 pts, tgt->r,tgt->g,tgt->b);

        spawnTarget(bestIdx,tgt->type);
        float spd=1.0f+(g_round-1)*0.4f;
        g_targets[bestIdx].vel.x*=spd;
        g_targets[bestIdx].vel.y*=spd;
    } else {
        /* Miss resets combo */
        g_combo=0; g_comboTimer=0;
    }

    /* Spawn bullet tracer */
    for(int i=0;i<MAX_BULLETS;i++){
        if(g_bullets[i].alive) continue;
        float spd=30.0f;
        g_bullets[i].pos=v3(0,0,0);
        g_bullets[i].vel=v3(rx*spd,ry*spd,rz*spd);
        g_bullets[i].life=1.0f;
        g_bullets[i].alive=1;
        break;
    }

    if(g_ammo==0) g_state=STATE_RELOADING;
}

/* =========================================================================
   UPDATE
   ========================================================================= */

void updateTargets(void)
{
    for(int i=0;i<MAX_TARGETS;i++){
        Target *t=&g_targets[i];
        if(!t->alive) continue;
        if(t->spawnAnim<1.0f){ t->spawnAnim+=g_dt*3; if(t->spawnAnim>1) t->spawnAnim=1; }
        t->bobPhase  +=g_dt*t->bobSpeed;
        t->spinAngle +=g_dt*t->spinSpeed;
        if(t->spinAngle>360) t->spinAngle-=360;
        t->pos.x+=t->vel.x*g_dt;
        t->pos.y+=t->vel.y*g_dt+sinf(t->bobPhase)*0.28f*g_dt;

        /* Green: periodic direction reversal */
        if(t->type==TYPE_GREEN){
            t->erraticTimer-=g_dt;
            if(t->erraticTimer<=0){
                t->erraticTimer=randf(0.3f,0.9f);
                t->vel.x=randf(-6,6)*(1.0f+(g_round-1)*0.4f);
                t->vel.y=randf(-4,4)*(1.0f+(g_round-1)*0.4f);
            }
        }

        /* Purple: flicker alpha */
        if(t->type==TYPE_PURPLE){
            t->ghostTimer+=g_dt;
            t->ghostAlpha=0.4f+0.5f*sinf(t->ghostTimer*4.5f);
        }

        /* Bounce */
        if(t->pos.x> 9.0f){t->pos.x= 9.0f;t->vel.x=-fabsf(t->vel.x);}
        if(t->pos.x<-9.0f){t->pos.x=-9.0f;t->vel.x= fabsf(t->vel.x);}
        if(t->pos.y> 4.8f){t->pos.y= 4.8f;t->vel.y=-fabsf(t->vel.y);}
        if(t->pos.y<-2.0f){t->pos.y=-2.0f;t->vel.y= fabsf(t->vel.y);}
        if(t->flashTimer>0) t->flashTimer-=g_dt*4;
    }
}

void updateBullets(void)
{
    for(int i=0;i<MAX_BULLETS;i++){
        Bullet *b=&g_bullets[i];
        if(!b->alive) continue;
        b->pos.x+=b->vel.x*g_dt;
        b->pos.y+=b->vel.y*g_dt;
        b->pos.z+=b->vel.z*g_dt;
        b->life-=g_dt*0.7f;
        if(b->life<=0||b->pos.z<-45) b->alive=0;
    }
}

void updateParticles(void)
{
    for(int i=0;i<MAX_PARTICLES;i++){
        Particle *p=&g_particles[i];
        if(!p->alive) continue;
        p->pos.x+=p->vel.x*g_dt;
        p->pos.y+=p->vel.y*g_dt;
        p->pos.z+=p->vel.z*g_dt;
        p->vel.y-=9.0f*g_dt;
        p->life-=g_dt*1.4f;
        if(p->life<=0) p->alive=0;
    }
}

void updateSplats(void)
{
    for(int i=0;i<MAX_SPLATS;i++){
        if(!g_splats[i].alive) continue;
        g_splats[i].life-=g_dt*2.0f;
        if(g_splats[i].life<=0) g_splats[i].alive=0;
    }
}

void updateRings(void)
{
    for(int i=0;i<MAX_RINGS;i++){
        if(!g_rings[i].alive) continue;
        g_rings[i].life-=g_dt*1.5f;
        if(g_rings[i].life<=0) g_rings[i].alive=0;
    }
}

void updatePopups(void)
{
    for(int i=0;i<MAX_POPUPS;i++){
        if(!g_popups[i].alive) continue;
        g_popups[i].sy+=g_dt*40.0f;   /* float upward */
        g_popups[i].life-=g_dt*1.2f;
        if(g_popups[i].life<=0) g_popups[i].alive=0;
    }
}

void update(void)
{
    int now=glutGet(GLUT_ELAPSED_TIME);
    g_dt=clampf((now-g_lastMs)/1000.0f,0,0.05f);
    g_lastMs=now;
    g_elapsed+=g_dt;

    if(g_muzzleFlash>0) g_muzzleFlash-=g_dt*9;
    if(g_shakeAmt>0)    g_shakeAmt   -=g_dt*6;

    if(g_state==STATE_PLAYING){
        g_timeLeft-=g_dt;
        if(g_timeLeft<=0){
            g_timeLeft=0;
            if(g_score>g_hiScore) g_hiScore=g_score;
            g_state=(g_round>=MAX_ROUNDS)?STATE_GAME_OVER:STATE_ROUND_END;
            glutSetCursor(GLUT_CURSOR_LEFT_ARROW);
            return;
        }
        if(g_comboTimer>0){ g_comboTimer-=g_dt; if(g_comboTimer<=0) g_combo=0; }
        updateTargets(); updateBullets(); updateParticles();
        updateSplats(); updateRings(); updatePopups();
        g_camBob+=g_dt;
    }
    else if(g_state==STATE_RELOADING){
        g_reloadProg+=g_dt/RELOAD_TIME;
        updateBullets(); updateParticles();
        updateSplats(); updateRings(); updatePopups();
        if(g_reloadProg>=1.0f){
            g_reloadProg=0; g_ammo=STARTING_AMMO;
            g_state=STATE_PLAYING;
        }
    }
}

/* =========================================================================
   2D HELPERS
   ========================================================================= */

void begin2D(void)
{
    glMatrixMode(GL_PROJECTION);
    glPushMatrix(); glLoadIdentity();
    gluOrtho2D(0,WINDOW_W,0,WINDOW_H);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix(); glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
}

void end2D(void)
{
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
}

void drawFilledRect(float x,float y,float w,float h)
{
    glBegin(GL_QUADS);
    glVertex2f(x,y); glVertex2f(x+w,y);
    glVertex2f(x+w,y+h); glVertex2f(x,y+h);
    glEnd();
}

void drawBorderRect(float x,float y,float w,float h,float thick)
{
    drawFilledRect(x,y+h-thick,w,thick);
    drawFilledRect(x,y,w,thick);
    drawFilledRect(x,y,thick,h);
    drawFilledRect(x+w-thick,y,thick,h);
}

void drawRoundedBar(float x,float y,float w,float h,float fill,float fr,float fg,float fb)
{
    glColor4f(0.08f,0.08f,0.08f,0.8f);
    drawFilledRect(x,y,w,h);
    glColor4f(fr,fg,fb,0.9f);
    drawFilledRect(x+1,y+1,(w-2)*clampf(fill,0,1),h-2);
    glColor4f(1,1,1,0.25f);
    drawBorderRect(x,y,w,h,1);
}

void putStr(float x,float y,const char*s,void*font)
{
    glRasterPos2f(x,y);
    for(;*s;s++) glutBitmapCharacter(font,(unsigned char)*s);
}

void putStrCentered(float cy,const char*s,void*font)
{
    int len=glutBitmapLength(font,(const unsigned char*)s);
    putStr(WINDOW_W/2.0f-len/2.0f,cy,s,font);
}

/* =========================================================================
   ===================================================================
   MODULE 3: CROSSHAIR (uses DDA lines)
   ===================================================================
   ========================================================================= */

void renderCrosshair(void)
{
    float cx=WINDOW_W/2.0f, cy=WINDOW_H/2.0f;
    float gap=10, arm=18;

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glPointSize(1.5f);

    /* ------ DDA lines for crosshair arms ------ */
    /* Shadow */
    glColor4f(0,0,0,0.5f);
    drawLineDDA(cx-gap-arm+2,cy-1, cx-gap+2,cy-1);
    drawLineDDA(cx+gap+2,cy-1,     cx+gap+arm+2,cy-1);
    drawLineDDA(cx+2,cy-gap-arm-1, cx+2,cy-gap-1);
    drawLineDDA(cx+2,cy+gap-1,     cx+2,cy+gap+arm-1);

    /* Main arms - DDA */
    glColor4f(0.1f,1.0f,0.45f,0.95f);
    drawLineDDA(cx-gap-arm,cy, cx-gap,cy);
    drawLineDDA(cx+gap,cy,     cx+gap+arm,cy);
    drawLineDDA(cx,cy-gap-arm, cx,cy-gap);
    drawLineDDA(cx,cy+gap,     cx,cy+gap+arm);

    /* Corner ticks - Bresenham */
    glColor4f(0.1f,1.0f,0.45f,0.5f);
    drawLineBresenham((int)(cx-6),(int)(cy+gap+arm+4),(int)(cx+6),(int)(cy+gap+arm+4));

    /* Centre dot */
    glPointSize(5);
    glColor4f(1,0.3f,0.3f,1);
    glBegin(GL_POINTS); glVertex2f(cx,cy); glEnd();

    /* Midpoint circle ring around crosshair */
    glColor4f(0.1f,1.0f,0.45f,0.18f);
    glPointSize(1.2f);
    drawCircleMidpoint(cx,cy,gap+arm+8);

    glPointSize(1); glLineWidth(1); glDisable(GL_BLEND);
}

/* =========================================================================
   2D SPLATS
   ========================================================================= */

void renderSplats(void)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    for(int i=0;i<MAX_SPLATS;i++){
        Splat *s=&g_splats[i];
        if(!s->alive) continue;
        float a=s->life*0.7f;
        float r=s->radius*(2.0f-s->life);
        glColor4f(s->r,s->g,s->b,a);
        glBegin(GL_TRIANGLE_FAN);
        glVertex2f(s->sx,s->sy);
        int segs=14;
        for(int j=0;j<=segs;j++){
            float ang=(float)j/segs*2*PI;
            float rr=r*(0.6f+0.4f*sinf(ang*4+s->life*6));
            glVertex2f(s->sx+cosf(ang)*rr,s->sy+sinf(ang)*rr);
        }
        glEnd();
    }
    glDisable(GL_BLEND);
}

/* =========================================================================
   RING EFFECTS  (Midpoint circle drawn as expanding ring)
   ========================================================================= */

void renderRings(void)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glPointSize(2.2f);
    for(int i=0;i<MAX_RINGS;i++){
        Ring *rg=&g_rings[i];
        if(!rg->alive) continue;
        float t=1.0f-rg->life;
        float radius=rg->maxRadius*t;
        float alpha =rg->life*0.85f;
        glColor4f(rg->r,rg->g,rg->b,alpha);
        /* Midpoint circle for ring effect */
        drawCircleMidpoint(rg->sx,rg->sy,radius);
        /* Second thinner ring */
        glColor4f(rg->r,rg->g,rg->b,alpha*0.4f);
        drawCircleMidpoint(rg->sx,rg->sy,radius*0.6f);
    }
    glPointSize(1);
    glDisable(GL_BLEND);
}

/* =========================================================================
   SCORE POPUPS
   ========================================================================= */

void renderPopups(void)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    char buf[32];
    for(int i=0;i<MAX_POPUPS;i++){
        ScorePopup *p=&g_popups[i];
        if(!p->alive) continue;
        float scale=lerpf(1.6f,0.8f,1.0f-p->life);
        glColor4f(p->r,p->g,p->b,p->life);

        /* Use scaling transform for pop-in */
        glPushMatrix();
        applyTranslation(p->sx,p->sy);
        applyScaling(scale,scale);

        if(p->value>=200) sprintf(buf,"x%d  +%d",p->value/25,p->value);
        else              sprintf(buf,"+%d",p->value);

        void *font=(p->value>=100)?GLUT_BITMAP_HELVETICA_18:GLUT_BITMAP_HELVETICA_12;
        int len=glutBitmapLength(font,(const unsigned char*)buf);
        putStr(-len/2.0f,0,buf,font);
        glPopMatrix();
    }
    glDisable(GL_BLEND);
}

/* =========================================================================
   ===================================================================
   MODULE 4: MINI RADAR  (uses Midpoint Circle + 2D transforms)
   ===================================================================
   Shows all targets as dots on a top-down mini-map
   ========================================================================= */

void renderRadar(void)
{
    float rx=WINDOW_W-100.0f, ry=110.0f, rad=80.0f;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);

    /* Background disc */
    glColor4f(0,0,0,0.55f);
    drawFilledCircle(rx,ry,rad,36);

    /* Radar rings via Midpoint Circle Algorithm */
    glColor4f(0.1f,0.8f,0.3f,0.18f);
    glPointSize(1.0f);
    drawCircleMidpoint(rx,ry,rad*0.33f);
    drawCircleMidpoint(rx,ry,rad*0.66f);
    drawCircleMidpoint(rx,ry,rad);

    /* Cross hair */
    glColor4f(0.1f,0.8f,0.3f,0.2f);
    drawLineDDA(rx-rad,ry, rx+rad,ry);
    drawLineDDA(rx,ry-rad, rx,ry+rad);

    /* Target dots */
    glPointSize(5.0f);
    for(int i=0;i<MAX_TARGETS;i++){
        Target *t=&g_targets[i];
        if(!t->alive) continue;
        /* Map world x [-10,10] and z [-24,-5] to radar coords */
        float dx= t->pos.x / 10.0f * rad * 0.9f;
        float dz=(-t->pos.z - 14.5f) / 9.5f * rad * 0.9f;
        float alpha=(t->type==TYPE_PURPLE)?t->ghostAlpha:1.0f;
        glColor4f(t->r,t->g,t->b,alpha);
        glBegin(GL_POINTS);
        glVertex2f(rx+dx, ry+dz);
        glEnd();
    }

    /* Camera direction indicator - rotation transform */
    glPushMatrix();
    applyTranslation(rx,ry);
    applyRotation(-g_yaw);
    glColor4f(1,1,1,0.8f);
    glBegin(GL_TRIANGLES);
    glVertex2f(0,14); glVertex2f(-6,-4); glVertex2f(6,-4);
    glEnd();
    glPopMatrix();

    /* Border */
    glColor4f(0.1f,0.8f,0.3f,0.4f);
    glPointSize(1.5f);
    drawCircleMidpoint(rx,ry,rad);

    /* Label */
    glColor4f(0.1f,0.8f,0.3f,0.7f);
    putStr(rx-10,ry-rad-14,"RADAR",GLUT_BITMAP_HELVETICA_12);

    glPointSize(1); glDisable(GL_BLEND);
}

/* =========================================================================
   ===================================================================
   MODULE 5: ALGORITHM DEMO PANEL (bottom-right overlay)
   Shows which algorithm is active with shear transform for flair
   ===================================================================
   ========================================================================= */

void renderAlgorithmDemo(void)
{
    float px=WINDOW_W-220.0f, py=198.0f;
    float pw=210.0f, ph=88.0f;

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);

    /* Panel background with shear */
    glPushMatrix();
    applyTranslation(px+pw/2,py+ph/2);
    applyShearX(-0.08f);
    applyTranslation(-pw/2,-ph/2);
    glColor4f(0.05f,0.05f,0.10f,0.80f);
    drawFilledRect(0,0,pw,ph);
    glColor4f(0.15f,0.9f,0.5f,0.35f);
    drawBorderRect(0,0,pw,ph,1);
    glPopMatrix();

    /* Text labels */
    glColor4f(0.15f,0.9f,0.5f,0.8f);
    putStr(px+6,py+68,"ALGORITHMS ACTIVE",GLUT_BITMAP_HELVETICA_12);

    glColor4f(1.0f,0.85f,0.1f,0.9f);
    putStr(px+6,py+50,"DDA      : Crosshair arms",GLUT_BITMAP_HELVETICA_12);
    glColor4f(0.5f,0.8f,1.0f,0.9f);
    putStr(px+6,py+34,"Bresenham: Ammo ticks",GLUT_BITMAP_HELVETICA_12);
    glColor4f(1.0f,0.5f,0.9f,0.9f);
    putStr(px+6,py+18,"Midpoint : Radar rings",GLUT_BITMAP_HELVETICA_12);

    glDisable(GL_BLEND);
}

/* =========================================================================
   ===================================================================
   MODULE 6: TRANSFORM DEMO WIDGET
   Shows a spinning/shearing shape to visually demonstrate transforms
   ===================================================================
   ========================================================================= */

void renderTransformDemo(void)
{
    float wx=80.0f, wy=200.0f;

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);

    /* Background panel */
    glColor4f(0.05f,0.05f,0.10f,0.75f);
    drawFilledRect(wx-5,wy-5,130,130);
    glColor4f(0.9f,0.5f,0.1f,0.3f);
    drawBorderRect(wx-5,wy-5,130,130,1);

    glColor4f(0.9f,0.5f,0.1f,0.75f);
    putStr(wx-2,wy+116,"TRANSFORMS",GLUT_BITMAP_HELVETICA_12);

    float cx=wx+60, cy=wy+55;

    /* 1. Rotation demo: spinning triangle */
    glPushMatrix();
    applyTranslation(cx-28,cy+8);
    applyRotation(g_elapsed*60.0f);
    glColor4f(1.0f,0.8f,0.1f,0.85f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(0,14); glVertex2f(-12,-7); glVertex2f(12,-7);
    glEnd();
    glPopMatrix();

    /* 2. Scaling demo: pulsing circle */
    float sc=0.7f+0.3f*sinf(g_elapsed*3.0f);
    glPushMatrix();
    applyTranslation(cx+28,cy+8);
    applyScaling(sc,sc);
    glColor4f(0.3f,0.8f,1.0f,0.85f);
    drawCircleMidpoint(0,0,14);
    glPopMatrix();

    /* 3. Shear demo: shearing square */
    glPushMatrix();
    applyTranslation(cx-28,cy-26);
    applyShearX(0.4f*sinf(g_elapsed*2.0f));
    glColor4f(0.9f,0.3f,1.0f,0.85f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(-11,-9); glVertex2f(11,-9);
    glVertex2f(11,9); glVertex2f(-11,9);
    glEnd();
    glPopMatrix();

    /* 4. Reflection demo: mirrored chevron */
    glPushMatrix();
    applyTranslation(cx+28,cy-26);
    glColor4f(0.2f,1.0f,0.4f,0.85f);
    glBegin(GL_LINE_STRIP);
    glVertex2f(-10,0); glVertex2f(0,10); glVertex2f(10,0);
    glEnd();
    applyReflectionX();
    glColor4f(0.2f,1.0f,0.4f,0.4f);
    glBegin(GL_LINE_STRIP);
    glVertex2f(-10,0); glVertex2f(0,10); glVertex2f(10,0);
    glEnd();
    glPopMatrix();

    /* Labels */
    glColor4f(0.9f,0.9f,0.9f,0.55f);
    putStr(wx+2, wy+4, "Rot  Scl  Shr  Ref",GLUT_BITMAP_HELVETICA_12);

    glDisable(GL_BLEND);
}

/* =========================================================================
   HUD
   ========================================================================= */

void renderHUD(void)
{
    char buf[128];
    begin2D();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);

    /* ── TOP BAR ── */
    glColor4f(0,0,0,0.68f);
    drawFilledRect(0,WINDOW_H-56,WINDOW_W,56);
    glColor4f(0.15f,1.0f,0.5f,0.4f);
    drawFilledRect(0,WINDOW_H-57,WINDOW_W,2);

    /* SCORE */
    glColor3f(0.9f,0.75f,0.1f);
    putStr(16,WINDOW_H-22,"SCORE",GLUT_BITMAP_HELVETICA_12);
    sprintf(buf,"%06d",g_score);
    glColor3f(1,1,1);
    putStr(16,WINDOW_H-44,buf,GLUT_BITMAP_HELVETICA_18);

    /* HI SCORE */
    glColor3f(0.5f,0.5f,0.5f);
    putStr(115,WINDOW_H-22,"BEST",GLUT_BITMAP_HELVETICA_12);
    sprintf(buf,"%06d",g_hiScore);
    glColor3f(0.65f,0.65f,0.65f);
    putStr(115,WINDOW_H-44,buf,GLUT_BITMAP_HELVETICA_18);

    /* COMBO */
    if(g_combo>=2){
        float cf=(g_combo>=8)?1.0f:(g_combo>=5)?0.9f:0.7f;
        glColor4f(1.0f,cf*0.4f,0.0f,0.95f);
        sprintf(buf,"x%d COMBO!",g_combo);
        putStr(220,WINDOW_H-38,buf,GLUT_BITMAP_HELVETICA_18);
    }

    /* ROUND */
    sprintf(buf,"ROUND %d / %d",g_round,MAX_ROUNDS);
    glColor3f(0.5f,0.8f,1.0f);
    int rlen=glutBitmapLength(GLUT_BITMAP_HELVETICA_18,(const unsigned char*)buf);
    putStr(WINDOW_W/2.0f-rlen/2.0f,WINDOW_H-38,buf,GLUT_BITMAP_HELVETICA_18);

    /* TIMER */
    int secs=(int)ceilf(g_timeLeft);
    sprintf(buf,"%02d",secs);
    float tc=g_timeLeft/ROUND_TIME;
    float tr=lerpf(1.0f,0.1f,tc), tg=lerpf(0.1f,1.0f,tc);
    if(g_timeLeft<10 && (int)(g_elapsed*4)%2==0){tr=1;tg=1;}
    glColor3f(tr,tg,0.1f);
    putStr(WINDOW_W-108,WINDOW_H-22,"TIME",GLUT_BITMAP_HELVETICA_12);
    putStr(WINDOW_W- 90,WINDOW_H-44,buf,GLUT_BITMAP_HELVETICA_18);
    drawRoundedBar(WINDOW_W-136,WINDOW_H-52,126,8,g_timeLeft/ROUND_TIME,tr,tg,0.1f);

    /* ── AMMO STRIP (bottom left) ── */
    glColor4f(0,0,0,0.60f);
    drawFilledRect(0,0,WINDOW_W,44);
    glColor4f(0.15f,1.0f,0.5f,0.35f);
    drawFilledRect(0,43,WINDOW_W,2);

    glColor3f(0.8f,0.8f,0.8f);
    putStr(12,28,"AMMO",GLUT_BITMAP_HELVETICA_12);

    /* Bullet icons using Bresenham ticks */
    for(int i=0;i<STARTING_AMMO;i++){
        float bx=12.0f+i*12.5f;
        float by=6.0f;
        if(i<g_ammo){
            glColor3f(1.0f,0.85f,0.1f);
            drawFilledRect(bx,by,9,14);
            glColor3f(0.6f,0.35f,0.0f);
            drawFilledRect(bx,by+12,9,2);
            /* Bresenham line on bullet casing */
            glColor4f(1,1,0.5f,0.5f);
            glPointSize(1);
            drawLineBresenham((int)bx+1,(int)by+4,(int)bx+7,(int)by+4);
        } else {
            glColor3f(0.2f,0.2f,0.2f);
            drawFilledRect(bx,by,9,14);
        }
    }

    /* RELOAD indicator */
    if(g_state==STATE_RELOADING){
        glColor4f(0,0,0,0.75f);
        drawFilledRect(WINDOW_W/2-120,WINDOW_H/2-68,240,56);
        glColor4f(1,0.3f,0.1f,0.9f);
        drawBorderRect(WINDOW_W/2-120,WINDOW_H/2-68,240,56,2);
        glColor3f(1,0.6f,0.1f);
        putStrCentered(WINDOW_H/2-18,"!! RELOADING !!",GLUT_BITMAP_HELVETICA_18);
        drawRoundedBar(WINDOW_W/2-100,WINDOW_H/2-62,200,16,g_reloadProg,1,0.6f,0.1f);
    }

    /* ACCURACY */
    float acc=(g_shots>0)?(float)g_hits/g_shots*100:0;
    sprintf(buf,"ACC:%.0f%%  HIT:%d  MAX-COMBO:x%d",acc,g_hits,g_maxCombo);
    glColor3f(0.55f,0.85f,0.55f);
    putStr(WINDOW_W/2.0f-glutBitmapLength(GLUT_BITMAP_HELVETICA_12,(const unsigned char*)buf)/2.0f,
           6,buf,GLUT_BITMAP_HELVETICA_12);

    /* Target legend (bottom right) */
    float lx=WINDOW_W-230.0f, ly=6.0f;
    struct { float r,g,b; const char* lbl; } legend[5]={
        {0.95f,0.22f,0.18f,"RED  +10"},
        {0.98f,0.88f,0.10f,"YEL  +25"},
        {0.20f,0.55f,1.00f,"BLU  +50"},
        {0.10f,1.00f,0.30f,"GRN  +75"},
        {0.75f,0.25f,1.00f,"PRP +100"},
    };
    for(int i=0;i<5;i++){
        glColor3f(legend[i].r,legend[i].g,legend[i].b);
        drawFilledCircle(lx,ly+8.0f,5,12);
        glColor3f(0.75f,0.75f,0.75f);
        putStr(lx+9,ly+3,legend[i].lbl,GLUT_BITMAP_HELVETICA_12);
        lx+=46;
    }

    /* Muzzle flash vignette */
    if(g_muzzleFlash>0){
        glColor4f(1,0.9f,0.5f,g_muzzleFlash*0.28f);
        drawFilledRect(0,0,WINDOW_W,WINDOW_H);
    }

    glDisable(GL_BLEND);

    /* Radar, algorithm demo, transform widget */
    renderRadar();
    renderAlgorithmDemo();
    renderTransformDemo();

    end2D();
}

/* =========================================================================
   MENU / OVERLAY SCREENS
   ========================================================================= */

void renderMenu(void)
{
    begin2D();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);

    glColor4f(0,0,0,0.80f);
    drawFilledRect(0,0,WINDOW_W,WINDOW_H);

    /* Title box */
    glColor4f(0.06f,0.06f,0.10f,0.96f);
    drawFilledRect(WINDOW_W/2-280,WINDOW_H/2-190,560,400);
    glColor4f(0.15f,1.0f,0.5f,0.6f);
    drawBorderRect(WINDOW_W/2-280,WINDOW_H/2-190,560,400,2);

    /* Decorative circles (Midpoint) */
    glColor4f(0.15f,1.0f,0.5f,0.07f);
    glPointSize(1.5f);
    drawCircleMidpoint(WINDOW_W/2,WINDOW_H/2+10,240);
    drawCircleMidpoint(WINDOW_W/2,WINDOW_H/2+10,200);

    glColor3f(0.15f,1.0f,0.5f);
    putStrCentered(WINDOW_H/2+178,"3D  SHOOTING  GALLERY",GLUT_BITMAP_TIMES_ROMAN_24);
    glColor3f(0.5f,0.5f,0.5f);
    putStrCentered(WINDOW_H/2+152,"Computer Graphics Project -- OpenGL / GLUT",GLUT_BITMAP_HELVETICA_12);

    glColor3f(0.65f,0.65f,0.65f);
    putStrCentered(WINDOW_H/2+120,"-- Controls --",GLUT_BITMAP_HELVETICA_12);
    glColor3f(1.0f,0.85f,0.1f);  putStrCentered(WINDOW_H/2+100,"Move Mouse = Aim",GLUT_BITMAP_HELVETICA_12);
    glColor3f(0.95f,0.3f,0.25f); putStrCentered(WINDOW_H/2+84, "Left Click = Shoot",GLUT_BITMAP_HELVETICA_12);
    glColor3f(0.5f,0.8f,1.0f);   putStrCentered(WINDOW_H/2+68, "R = Reload  |  P = Pause",GLUT_BITMAP_HELVETICA_12);

    /* Target legend with shear applied */
    glColor3f(0.65f,0.65f,0.65f);
    putStrCentered(WINDOW_H/2+44,"-- Target Types --",GLUT_BITMAP_HELVETICA_12);

    float ty=WINDOW_H/2+10;
    struct { float r,g,b; const char*txt; float rad; } tt[5]={
        {0.95f,0.22f,0.18f,"Red    +10  (large, slow)",0.10f},
        {0.98f,0.88f,0.10f,"Yellow +25  (medium)",0.08f},
        {0.20f,0.55f,1.00f,"Blue   +50  (small, fast)",0.07f},
        {0.10f,1.00f,0.30f,"Green  +75  (tiny, erratic)  NEW",0.06f},
        {0.75f,0.25f,1.00f,"Purple+100  (ghost, flickers) NEW",0.07f},
    };
    for(int i=0;i<5;i++){
        glColor3f(tt[i].r,tt[i].g,tt[i].b);
        drawFilledCircle(WINDOW_W/2-160,ty+5,8,14);
        glColor3f(0.8f,0.8f,0.8f);
        putStr(WINDOW_W/2-145,ty,tt[i].txt,GLUT_BITMAP_HELVETICA_12);
        ty-=18;
    }

    glColor3f(0.5f,0.5f,0.5f);
    putStrCentered(WINDOW_H/2-115,"Algorithms: DDA, Bresenham, Midpoint Circle",GLUT_BITMAP_HELVETICA_12);
    putStrCentered(WINDOW_H/2-131,"Transforms: Translation, Rotation, Scaling, Reflection, Shear",GLUT_BITMAP_HELVETICA_12);

    if((int)(g_elapsed*2)%2==0){
        glColor3f(0.15f,1.0f,0.5f);
        putStrCentered(WINDOW_H/2-163,"[ CLICK TO START ]",GLUT_BITMAP_HELVETICA_18);
    }

    glPointSize(1); glDisable(GL_BLEND);
    end2D();
}

void renderPauseScreen(void)
{
    begin2D();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0,0,0,0.65f);
    drawFilledRect(0,0,WINDOW_W,WINDOW_H);
    glColor4f(0.06f,0.06f,0.12f,0.96f);
    drawFilledRect(WINDOW_W/2-170,WINDOW_H/2-70,340,140);
    glColor4f(0.5f,0.8f,1.0f,0.7f);
    drawBorderRect(WINDOW_W/2-170,WINDOW_H/2-70,340,140,2);
    glColor3f(0.5f,0.8f,1.0f);
    putStrCentered(WINDOW_H/2+36,"PAUSED",GLUT_BITMAP_TIMES_ROMAN_24);
    glColor3f(0.7f,0.7f,0.7f);
    putStrCentered(WINDOW_H/2+6, "Press [P] to Resume",GLUT_BITMAP_HELVETICA_18);
    putStrCentered(WINDOW_H/2-22,"Press [ESC] to Quit", GLUT_BITMAP_HELVETICA_12);
    glDisable(GL_BLEND);
    end2D();
}

void renderRoundEndScreen(void)
{
    char buf[64];
    begin2D();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0,0,0,0.72f);
    drawFilledRect(0,0,WINDOW_W,WINDOW_H);
    glColor4f(0.06f,0.06f,0.12f,0.96f);
    drawFilledRect(WINDOW_W/2-200,WINDOW_H/2-110,400,220);
    glColor4f(0.98f,0.88f,0.1f,0.8f);
    drawBorderRect(WINDOW_W/2-200,WINDOW_H/2-110,400,220,2);
    glColor3f(1.0f,0.85f,0.0f);
    sprintf(buf,"ROUND %d COMPLETE!",g_round-1);
    putStrCentered(WINDOW_H/2+88,buf,GLUT_BITMAP_TIMES_ROMAN_24);
    sprintf(buf,"SCORE : %d",g_score);
    glColor3f(1,1,1);
    putStrCentered(WINDOW_H/2+56,buf,GLUT_BITMAP_HELVETICA_18);
    float acc=(g_shots>0)?(float)g_hits/g_shots*100:0;
    sprintf(buf,"ACCURACY : %.0f%%  (%d/%d)",acc,g_hits,g_shots);
    glColor3f(0.7f,0.9f,0.7f);
    putStrCentered(WINDOW_H/2+30,buf,GLUT_BITMAP_HELVETICA_12);
    sprintf(buf,"MAX COMBO : x%d",g_maxCombo);
    glColor3f(1.0f,0.6f,0.1f);
    putStrCentered(WINDOW_H/2+10,buf,GLUT_BITMAP_HELVETICA_12);
    if((int)(g_elapsed*2)%2==0){
        glColor3f(0.15f,1.0f,0.5f);
        putStrCentered(WINDOW_H/2-56,"[ CLICK ] for Next Round",GLUT_BITMAP_HELVETICA_18);
    }
    glDisable(GL_BLEND);
    end2D();
}

void renderGameOverScreen(void)
{
    char buf[64];
    begin2D();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0,0,0,0.80f);
    drawFilledRect(0,0,WINDOW_W,WINDOW_H);
    glColor4f(0.06f,0.06f,0.12f,0.96f);
    drawFilledRect(WINDOW_W/2-220,WINDOW_H/2-130,440,270);
    glColor4f(0.95f,0.25f,0.2f,0.8f);
    drawBorderRect(WINDOW_W/2-220,WINDOW_H/2-130,440,270,2);
    glColor3f(0.95f,0.3f,0.2f);
    putStrCentered(WINDOW_H/2+110,"GAME  OVER",GLUT_BITMAP_TIMES_ROMAN_24);
    sprintf(buf,"FINAL SCORE : %06d",g_score);
    glColor3f(1.0f,0.85f,0.1f);
    putStrCentered(WINDOW_H/2+72,buf,GLUT_BITMAP_HELVETICA_18);
    if(g_score>=g_hiScore&&g_score>0){
        glColor3f(0.15f,1.0f,0.5f);
        putStrCentered(WINDOW_H/2+46,"*** NEW HIGH SCORE! ***",GLUT_BITMAP_HELVETICA_12);
    } else {
        sprintf(buf,"BEST : %06d",g_hiScore);
        glColor3f(0.55f,0.55f,0.55f);
        putStrCentered(WINDOW_H/2+46,buf,GLUT_BITMAP_HELVETICA_12);
    }
    float acc=(g_shots>0)?(float)g_hits/g_shots*100:0;
    sprintf(buf,"ACCURACY : %.0f%%  |  HITS : %d  |  MAX COMBO : x%d",acc,g_hits,g_maxCombo);
    glColor3f(0.55f,0.85f,0.55f);
    putStrCentered(WINDOW_H/2+22,buf,GLUT_BITMAP_HELVETICA_12);
    if((int)(g_elapsed*2)%2==0){
        glColor3f(0.15f,1.0f,0.5f);
        putStrCentered(WINDOW_H/2-42,"[ CLICK ] to Play Again",GLUT_BITMAP_HELVETICA_18);
    }
    glColor3f(0.4f,0.4f,0.4f);
    putStrCentered(WINDOW_H/2-74,"[ESC] to Quit",GLUT_BITMAP_HELVETICA_12);
    glDisable(GL_BLEND);
    end2D();
}

/* =========================================================================
   ===================================================================
   MODULE 7: 3D WORLD RENDERING (animated scene)
   ===================================================================
   ========================================================================= */

void drawGalleryRoom(void)
{
    /* FLOOR – checkered */
    for(int xi=-12;xi<12;xi++){
        for(int zi=-28;zi<4;zi++){
            int chk=(xi+zi)&1;
            if(chk) glColor3f(0.22f,0.20f,0.23f);
            else    glColor3f(0.13f,0.12f,0.15f);
            glBegin(GL_QUADS);
            glVertex3f(xi,  -2.0f,zi);
            glVertex3f(xi+1,-2.0f,zi);
            glVertex3f(xi+1,-2.0f,zi+1);
            glVertex3f(xi,  -2.0f,zi+1);
            glEnd();
        }
    }

    /* CEILING */
    glColor3f(0.09f,0.09f,0.12f);
    glBegin(GL_QUADS);
    glVertex3f(-12,6,-28); glVertex3f(12,6,-28);
    glVertex3f(12,6,4);    glVertex3f(-12,6,4);
    glEnd();

    /* BACK WALL – brick rows */
    for(int row=0;row<9;row++){
        for(int col=0;col<12;col++){
            float shade=0.26f+randf(-0.02f,0.02f);
            if((row+col)%3==0) shade-=0.05f;
            glColor3f(shade*0.9f,shade*0.68f,shade*0.58f);
            float bx=-12.0f+col*2.2f;
            float by=-2.0f+row*1.0f;
            float off=(row%2==0)?0:1.1f;
            glBegin(GL_QUADS);
            glVertex3f(bx+off,   by,   -27.5f);
            glVertex3f(bx+off+2, by,   -27.5f);
            glVertex3f(bx+off+2, by+0.93f,-27.5f);
            glVertex3f(bx+off,   by+0.93f,-27.5f);
            glEnd();
        }
    }

    /* SIDE WALLS */
    glColor3f(0.16f,0.14f,0.13f);
    glBegin(GL_QUADS);
    glVertex3f(-12,-2,-28); glVertex3f(-12,-2,4);
    glVertex3f(-12, 6, 4);  glVertex3f(-12, 6,-28);
    glEnd();
    glBegin(GL_QUADS);
    glVertex3f(12,-2,4);  glVertex3f(12,-2,-28);
    glVertex3f(12, 6,-28); glVertex3f(12, 6,4);
    glEnd();

    /* LANE DIVIDER LINES on floor */
    glColor3f(0.13f,0.7f,0.3f);
    glLineWidth(1.5f);
    for(int li=0;li<3;li++){
        float lz=-8.0f-li*7.0f;
        glBegin(GL_LINES);
        glVertex3f(-12,-1.99f,lz); glVertex3f(12,-1.99f,lz);
        glEnd();
    }
    glLineWidth(1);

    /* CEILING LIGHTS */
    for(int li=0;li<5;li++){
        float lz=-4.0f-li*5.0f;
        /* Light panel */
        glColor3f(0.92f,0.88f,0.72f);
        glBegin(GL_QUADS);
        glVertex3f(-1.6f,5.95f,lz-0.6f);
        glVertex3f( 1.6f,5.95f,lz-0.6f);
        glVertex3f( 1.6f,5.95f,lz+0.6f);
        glVertex3f(-1.6f,5.95f,lz+0.6f);
        glEnd();
        /* Glow */
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        glColor4f(0.9f,0.88f,0.5f,0.07f);
        glBegin(GL_QUADS);
        glVertex3f(-3.5f,5.88f,lz-1.2f); glVertex3f(3.5f,5.88f,lz-1.2f);
        glVertex3f(3.5f, 5.88f,lz+1.2f); glVertex3f(-3.5f,5.88f,lz+1.2f);
        glEnd();
        glDisable(GL_BLEND);
    }

    /* SHOOTING POSITION LINE */
    glColor3f(0.15f,0.9f,0.4f);
    glLineWidth(2);
    glBegin(GL_LINES);
    glVertex3f(-12,-1.99f,-1); glVertex3f(12,-1.99f,-1);
    glEnd();
    glLineWidth(1);
}

void drawTarget(Target *t)
{
    glPushMatrix();
    glTranslatef(t->pos.x,t->pos.y,t->pos.z);
    float s=t->spawnAnim;
    glScalef(s,s,s);
    glRotatef(t->spinAngle,0,1,0);

    float alpha=(t->type==TYPE_PURPLE)?t->ghostAlpha:1.0f;

    if(t->type==TYPE_PURPLE){
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    }

    if(t->flashTimer>0){
        glColor4f(1,1,1,alpha);
        glutSolidSphere(t->radius*1.12f,22,22);
    } else {
        glColor4f(t->r,t->g,t->b,alpha);
        glutSolidSphere(t->radius,22,22);

        /* Outer ring */
        glColor4f(t->r*0.5f,t->g*0.5f,t->b*0.5f,alpha*0.8f);
        glutWireSphere(t->radius+0.09f,10,8);

        /* Bullseye ring */
        glColor4f(1,1,1,alpha*0.85f);
        glPushMatrix();
        glRotatef(90,1,0,0);
        glBegin(GL_LINE_LOOP);
        for(int j=0;j<32;j++){
            float a=j/32.0f*2*PI;
            glVertex3f(cosf(a)*t->radius*0.5f,sinf(a)*t->radius*0.5f,0.001f);
        }
        glEnd();
        glPopMatrix();

        /* Green target: extra small inner dot */
        if(t->type==TYPE_GREEN){
            glColor4f(0.8f,1.0f,0.2f,1.0f);
            glutSolidSphere(t->radius*0.3f,10,10);
        }
    }

    if(t->type==TYPE_PURPLE) glDisable(GL_BLEND);
    glPopMatrix();
}

void drawBullets(void)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glPointSize(7.0f);
    glBegin(GL_POINTS);
    for(int i=0;i<MAX_BULLETS;i++){
        if(!g_bullets[i].alive) continue;
        glColor4f(1.0f,0.95f,0.4f,g_bullets[i].life);
        glVertex3f(g_bullets[i].pos.x,g_bullets[i].pos.y,g_bullets[i].pos.z);
    }
    glEnd();
    glLineWidth(2.0f);
    glBegin(GL_LINES);
    for(int i=0;i<MAX_BULLETS;i++){
        Bullet *b=&g_bullets[i];
        if(!b->alive) continue;
        glColor4f(1.0f,0.7f,0.2f,b->life*0.9f);
        glVertex3f(b->pos.x,b->pos.y,b->pos.z);
        glColor4f(1.0f,0.3f,0.0f,0.0f);
        glVertex3f(b->pos.x-b->vel.x*0.04f,b->pos.y-b->vel.y*0.04f,b->pos.z-b->vel.z*0.04f);
    }
    glEnd();
    glLineWidth(1); glDisable(GL_BLEND);
}

void drawParticles(void)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_POINT_SMOOTH);
    for(int i=0;i<MAX_PARTICLES;i++){
        Particle *p=&g_particles[i];
        if(!p->alive) continue;
        glPointSize(p->size*p->life);
        glColor4f(p->r,p->g,p->b,p->life);
        glBegin(GL_POINTS);
        glVertex3f(p->pos.x,p->pos.y,p->pos.z);
        glEnd();
    }
    glDisable(GL_BLEND);
}

void drawMuzzleFlash(void)
{
    if(g_muzzleFlash<=0) return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    glColor4f(1.0f,0.8f,0.3f,g_muzzleFlash*0.7f);
    glPushMatrix();
    glTranslatef(0.3f,-0.22f,-0.5f);
    glRotatef(90,0,1,0);
    glutSolidCone(0.09f,0.28f,10,4);
    glPopMatrix();
    glDisable(GL_BLEND);
}

void render3DWorld(void)
{
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-0.74f,0.74f,-0.49f,0.49f,0.75f,65.0f);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    /* Camera bob (subtle vertical sway) */
    float bob=sinf(g_camBob*1.8f)*0.018f;

    /* Screen shake */
    float shx=0,shy=0;
    if(g_shakeAmt>0){
        shx=randf(-g_shakeAmt*0.4f,g_shakeAmt*0.4f);
        shy=randf(-g_shakeAmt*0.4f,g_shakeAmt*0.4f);
    }

    glTranslatef(shx,shy+bob,0);
    glRotatef(-g_pitch,1,0,0);
    glRotatef(-g_yaw,  0,1,0);

    /* Directional lighting */
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    GLfloat lpos[]={3,8,-6,0};
    GLfloat lamb[]={0.30f,0.30f,0.34f,1};
    GLfloat ldif[]={0.88f,0.82f,0.76f,1};
    glLightfv(GL_LIGHT0,GL_POSITION,lpos);
    glLightfv(GL_LIGHT0,GL_AMBIENT, lamb);
    glLightfv(GL_LIGHT0,GL_DIFFUSE, ldif);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK,GL_AMBIENT_AND_DIFFUSE);

    drawGalleryRoom();
    for(int i=0;i<MAX_TARGETS;i++)
        if(g_targets[i].alive) drawTarget(&g_targets[i]);

    glDisable(GL_LIGHTING);
    drawBullets();
    drawParticles();
    drawMuzzleFlash();
}

/* =========================================================================
   GLUT CALLBACKS
   ========================================================================= */

void display(void)
{
    glClearColor(0.04f,0.04f,0.06f,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);

    render3DWorld();

    if(g_state==STATE_PLAYING||g_state==STATE_RELOADING){
        begin2D();
        renderSplats();
        renderRings();
        renderPopups();
        end2D();
        renderCrosshair();
        renderHUD();
    }
    else if(g_state==STATE_PAUSED){
        renderHUD();
        renderPauseScreen();
    }
    else if(g_state==STATE_MENU)      renderMenu();
    else if(g_state==STATE_ROUND_END) renderRoundEndScreen();
    else if(g_state==STATE_GAME_OVER) renderGameOverScreen();

    glutSwapBuffers();
}

void reshape(int w,int h)
{
    if(h==0) h=1;
    glViewport(0,0,w,h);
}

void idle(void){ update(); glutPostRedisplay(); }

void passiveMotion(int x,int y)
{
    if(g_state!=STATE_PLAYING&&g_state!=STATE_RELOADING) return;
    if(g_warpGuard){ g_warpGuard=0; return; }
    int cx=WINDOW_W/2,cy=WINDOW_H/2;
    int dx=x-cx, dy=y-cy;
    if(!dx&&!dy) return;
    g_yaw  +=dx*g_mouseSens;
    g_pitch-=dy*g_mouseSens;
    g_pitch=clampf(g_pitch,-75,75);
    if(g_yaw> 180) g_yaw-=360;
    if(g_yaw<-180) g_yaw+=360;
    g_warpGuard=1;
    glutWarpPointer(cx,cy);
}

void mouseButton(int button,int state,int x,int y)
{
    (void)x;(void)y;
    if(button!=GLUT_LEFT_BUTTON||state!=GLUT_DOWN) return;
    if(g_state==STATE_MENU)      { gameStart(); return; }
    if(g_state==STATE_ROUND_END) { nextRound(); return; }
    if(g_state==STATE_GAME_OVER) { gameStart(); return; }
    if(g_state==STATE_PLAYING)   { shootRay(); }
}

void keyboard(unsigned char key,int x,int y)
{
    (void)x;(void)y;
    switch(key){
        case 27: exit(0); break;
        case 'p':case 'P':
            if(g_state==STATE_PLAYING){ g_state=STATE_PAUSED; glutSetCursor(GLUT_CURSOR_LEFT_ARROW); }
            else if(g_state==STATE_PAUSED){ g_state=STATE_PLAYING; glutSetCursor(GLUT_CURSOR_NONE); }
            break;
        case 'r':case 'R':
            if(g_state==STATE_PLAYING&&g_ammo<STARTING_AMMO){
                g_state=STATE_RELOADING; g_reloadProg=0;
            }
            break;
    }
}

/* =========================================================================
   MAIN
   ========================================================================= */

int main(int argc,char **argv)
{
    srand((unsigned)time(NULL));
    glutInit(&argc,argv);
    glutInitDisplayMode(GLUT_DOUBLE|GLUT_RGB|GLUT_DEPTH);
    glutInitWindowSize(WINDOW_W,WINDOW_H);
    glutInitWindowPosition(80,60);
    glutCreateWindow("3D Shooting Gallery -- CG Project");

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_POINT_SMOOTH);
    glEnable(GL_LINE_SMOOTH);
    glHint(GL_POINT_SMOOTH_HINT,GL_NICEST);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);

    glutDisplayFunc    (display);
    glutReshapeFunc    (reshape);
    glutIdleFunc       (idle);
    glutPassiveMotionFunc(passiveMotion);
    glutMouseFunc      (mouseButton);
    glutKeyboardFunc   (keyboard);

    initTargets();
    g_lastMs=glutGet(GLUT_ELAPSED_TIME);
    glutMainLoop();
    return 0;
}
