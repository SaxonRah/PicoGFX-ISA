/* SPDX-License-Identifier: GPL-2.0-or-later
 * 3D on the daughter: textured triangles with a Z-buffer. The PC puts a scene
 * (points, triangles, textures) into the card's memory once and then sends only
 * the camera and what moves. See docs/PROTOCOL.md.
 *
 * It lives in the memory of the RGB565 surface and in the code tables of the
 * 256-color screen, so only one of the three can be on. The picture is drawn in
 * strips of 16 rows, so the Z-buffer needs only one strip, into a picture of one
 * byte per pixel, which is copied to the output words between two pictures of
 * the monitor: nothing half drawn is ever seen. Both cores draw strips. */
#ifndef PGFX_3D_H
#define PGFX_3D_H
#include "pgfx_screen.h"
enum { G3D_STRIP=16, G3D_POINTS=512, G3D_OBJECTS=16, G3D_MESHES=64, G3D_TEXTURES=192, G3D_LEVELS=32,
    G3D_CORNERS=24 /* of a wall */, G3D_LISTED=1024 /* walls in the list */, G3D_THINGS=48 /* in the list */ };
#define G3D_SCENE_MAX 51200u  /* bytes for a scene in the fast memory */
/* Addresses from here on are in the large memory (the PSRAM), if there is one. For a
 * scene there, the fast memory keeps the light table and the textures in use. */
#define G3D_LARGE 0x01000000u
/* The list of the walls to draw, for a level: 16-bit numbers. FFFF, x, y, z (1/256 units): the walls
 * after it are moved by this much, such as a door. Only while a level in the large memory is ready. */
#define G3D_LIST 0x02000000u
#define G3D_MOVE 0xffffu
/* FFFD: the walls after it, up to the next FFFF, have their other texture, such as a button that is pressed. */
#define G3D_OTHER 0xfffdu
/* FFFC, then 4 more: a flat picture that faces the camera, such as an explosion. Which one, x, y, z of its middle. */
#define G3D_PICTURE 0xfffcu
/* FFFE, then 9 more: a thing with a model, such as a monster. Which model, which of its frames, light
 * (0-255) + 256 for something held in front of the eye, x, y, z (1/256 units; held: 1/2048, right, up and ahead), yaw, pitch, roll. */
#define G3D_THING 0xfffeu
enum { G3D_THING_SIZE=10, G3D_HELD=256, G3D_LOOK=512 /* only the card: the light is what it finds for this one of g3d_fx.here */ };
/* Something flat over the picture, such as a status bar or a menu: 30 rows of 40 tiles of 8x8 pixels. First
 * 16 bits for each: which of the 8192 tiles that the card keeps, and from bit 14 on what it is: 0 empty,
 * 1 some pixels, 2 (G3D_SOLID) all. Then 256 colors, RGB565, and then the tiles; a pixel of 255 is not
 * drawn. It is at the end of the large memory. */
#define G3D_OVER 0x03000000u
enum { G3D_TILES=1200, G3D_TILES_KEPT=8192, G3D_OVER_COLORS=2*G3D_TILES, G3D_OVER_TILES=2944, G3D_OVER_SIZE=G3D_OVER_TILES+64*G3D_TILES_KEPT,
    G3D_SOLID=2 };
/* Or the card draws them itself (G3D_FLAT in G3D_SHORT). Then tile i is always at place i, and the memory after 1200 of
 * them holds pictures and letters: a byte for a pixel, row after row, each at a multiple of 8 from here. */
enum { G3D_ART=G3D_OVER_TILES+64*G3D_TILES, G3D_ART_SIZE=G3D_OVER_SIZE-G3D_ART };
/* What changes in a level from picture to picture (g3d_fx), used if CAMERA says so. In front of G3D_OVER. */
#define G3D_FX 0x04000000u
enum { G3D_LIGHTS=16, G3D_STYLES=64, G3D_BURSTS=256 };
/* Many small dots that fly on by themselves: see kinds[] in pgfx_3d.c. */
typedef struct {
    uint32_t born;         /* ms */
    uint16_t seed,count;
    int16_t at[3],to[3];   /* 1/256 units; to: where a trail ends, or how fast, in a second */
    uint8_t kind,color,zero[10];
} g3d_burst;
/* What is somewhere in a level: monsters, items, doors, the weapon. With G3D_FIND the card itself finds out which can be seen
 * and how bright they are, and draws the near ones first, so the PC only says what has changed. */
enum { G3D_HERES=256 };
enum { G3D_NOBODY, G3D_MODEL, G3D_GROUP /* walls, such as a door */, G3D_IMAGE /* as G3D_PICTURE */, G3D_KIND=3,
    G3D_IN_HAND=4 /* a model in front of the eye, its place in 1/2048 units */, G3D_FIXED=8 /* seen only if the part of the level where it is can be */,
    G3D_PRESSED=16 /* walls with their other textures */, G3D_SPINS=32 /* 100 degrees in a second */ };
typedef struct {
    uint8_t what,frame;    /* G3D_MODEL... and + G3D_FIXED... */
    uint16_t which;        /* model, group or picture */
    int16_t at[3];         /* 1/256 units */
    uint16_t turn[3];      /* yaw, pitch, roll */
} g3d_here;
typedef struct {
    uint32_t now;          /* ms, as in g3d_burst */
    uint16_t first,bursts; /* the oldest one in use, how many */
    uint16_t lights,heres,zero[2]; /* how many: heres: of here[] are in use, or empty */
    struct { float at[3],radius; } light[G3D_LIGHTS]; /* units; how bright: 32 for each unit that is left of the radius */
    uint8_t style[G3D_STYLES];  /* how bright, 66 is normal; 1-63: see g3d_wall */
    uint8_t texture[2][256];    /* which texture is there in place of each now; the same after G3D_OTHER */
    g3d_burst burst[G3D_BURSTS];/* a ring */
    g3d_here here[G3D_HERES];
} g3d_fx;
_Static_assert(sizeof(g3d_burst)==32&&sizeof(g3d_here)==16&&sizeof(g3d_fx)==848+32*G3D_BURSTS+16*G3D_HERES,"fx");
/* The same as G3D_LIST for CAMERA with G3D_FIND: the card itself puts the walls of the level that can be seen in front
 * (g3d_map), if it has one. Up to G3D_SHORTS numbers. More things in it, which are not in the other list: */
#define G3D_SHORT 0x05000000u
/* FFFB, then 5 more: x, y, z (1/256 units), the first wall, how many + 32768 for their other textures: a door. */
#define G3D_BOX 0xfffbu
/* FFFA, then 2 more: where in g3d_fx, how many numbers; and then those: what is new there. */
#define G3D_SET 0xfffau
/* FFF9, then 1 more: how many numbers; and then those: what to draw over the picture. It stays there for the next ones. Each
 * is one of these and its numbers. What reaches out of the 320x240 pixels ends it. */
#define G3D_FLAT 0xfff9u
enum { G3D_FLAT_FILL=1, /* x, y, w, h, color; 255: nothing is there any more */
    G3D_FLAT_IMAGE,     /* x, y, w, h, where in G3D_ART (in 8s), how; for G3D_CHANGED 16 more: the colors in place of 16-31 and 96-111 */
    G3D_FLAT_REPEAT,    /* x, y, w, h, where, its w, h: again and again, from the corner of the screen on */
    G3D_FLAT_TEXT,      /* x, y (-7: only the last row of it shows), n, where; then n letters, two in a number. 128x128 pixels are 16x16 letters, 0: nothing */
    G3D_FLAT_FADE,      /* three of four pixels black */
    G3D_FLAT_CURTAIN    /* n, where, h: a picture of 320xh as high as the screen comes down n rows */ };
enum { G3D_HOLES=1 /* a pixel of 255 is not drawn */, G3D_CHANGED=2 };
enum { G3D_SHORTS=4096 };
/* Which nodes, walls and leaves can be seen from the part of the level where the camera is, a bit for each. Only the card uses it. */
typedef struct { uint8_t node[4096],wall[8192],leaf[4096]; } g3d_seen;
/* And for each of g3d_fx.here: where it was when these were found: its leaf, and the wall below it, that its light is from. */
typedef struct { int16_t at[3]; uint16_t leaf,wall,known; } g3d_below; /* known: 1: wall, 2: leaf */
enum { G3D_ROOM=65536 /* for things that find none in the fast memory */ };
enum { G3D_RESERVED=G3D_OVER_SIZE+sizeof(g3d_fx)+2*G3D_SHORTS+sizeof(g3d_seen)+G3D_HERES*sizeof(g3d_below)+G3D_ROOM }; /* at the end of the large memory */
/* Commands for triangles, which are carried out as they come: pgfx_tri.h */
#define G3D_STREAM 0x06000000u
#define G3D_PART 262144u      /* one step of the memory check */
enum { G3D_LIVE=1, G3D_ALONE=2, G3D_LATE=4, G3D_OVERLAY=8, G3D_COLORS=16, G3D_MOVING=32, G3D_SWAY=64 /* as under water */, G3D_FIND=128 }; /* with g3d_fx; flags of CAMERA: with what is in G3D_OVER; with the colors there; do not wait for the monitor; and to compare: one core for the walls; the other helps only while a command waits */
enum { G3D_KEEP=1, G3D_FORGET=2 }; /* flags of SCENE: keep textures in the fast memory; but copy them for each picture again */
#define G3D_MAGIC 0x44334750u /* "PG3D" */
/* The scene, little endian; every offset is from its start and a multiple of 4. */
typedef struct {
    uint32_t magic;
    uint16_t points,tris,meshes,objects,textures,background; /* background: a color */
    uint32_t point_at,tri_at,mesh_at,object_at,texture_at;
    uint32_t light_at;    /* 32 light levels of 256 colors, dark first */
    uint32_t palette_at;  /* 256 RGB565 */
    uint32_t world_at;    /* 0, or a level: how many walls, then the offset of each; how many models, then those; how many pictures, then those; 0, or 1 and then g3d_map; how many g3d_group, then those themselves */
} g3d_header;
typedef struct { int16_t x,y,z,zero; } g3d_point;               /* 1/256 units */
typedef struct {
    uint16_t point[3];    /* of its mesh; clockwise as seen from the front */
    uint8_t texture,zero;
    uint8_t light[4];     /* at the three points */
    int16_t uv[3][2];     /* 1/16 texels of the full size texture; it repeats */
} g3d_face;
typedef struct { uint16_t point,points,tri,tris; int16_t center[3]; uint16_t radius; } g3d_mesh; /* sphere: 1/256 units */
enum { G3D_LIQUID=1, G3D_SKY=2 }; /* how a texture moves; the front of a sky is one more of the same size, 0 is not drawn there */
typedef struct { uint32_t at; uint8_t bits,levels,how,front; } g3d_texture; /* square, 1<<bits, 3-8; then half the size, levels in all */
/* A wall: flat, convex, any number of corners. Each of these four gives a value at a point:
 * v[0]*x+v[1]*y+v[2]*z+v[3], in units. */
typedef struct {
    float plane[4];       /* how far the point is in front of it */
    float s[4],t[4];      /* 1/65536 of the texture */
    float light[4];       /* 0-255 */
    float fine;           /* texels in a square unit */
    uint8_t corners,texture;
    uint8_t style,share;  /* so much (255: all) of its light changes with this one of g3d_fx; G3D_MAPPED: g3d_spots after the corners.
                           * G3D_STEADY, or G3D_MAPPED with a share: the lights near it do nothing to it, as with boxes in Quake */
    int16_t at[][3];      /* 1/256 units; clockwise as seen from the front */
} g3d_wall;
/* The light of a wall that is not even: a value for each 16x16 of Quake's texels, w*h of them for each style (0: g3d_fx
 * does not change it). Where a point of the wall is there: s * scale[0] + from[0], t * scale[1] + from[1]. */
enum { G3D_MAPPED=255, G3D_STEADY=254 };
typedef struct { float scale[2],from[2]; uint8_t w,h,styles,style[4],rough; } g3d_spots; /* rough: how much its slope changes from a value to the next, at most */
/* How a level is divided: a tree of planes. Planes and boxes are in 1/32 units. */
typedef struct {
    float plane[4];
    int16_t box[6];       /* least x, y, z, most */
    int16_t child[2];     /* in front of the plane, behind it; -1-n: a leaf. A node comes after its parent */
    uint16_t parent;
    uint16_t walls[2];    /* on the plane: seen from the front, from behind */
    uint16_t zero;
    uint32_t first;       /* those, in order[] */
} g3d_node;
typedef struct { uint32_t first,seen; uint16_t count,parent; } g3d_leaf; /* walls at it, in mark[]; which leaves can be seen from it, in seen[], as in Quake's files; 0xffffffff: all */
typedef struct { uint32_t nodes,leaves,orders,marks,seens, node_at,leaf_at,order_at,mark_at,seen_at; } g3d_map; /* how many, and where */
typedef struct { uint16_t wall,walls; int16_t box[6]; } g3d_group; /* walls that move together; least x, y, z, most: 1/32 units */
/* A model: small triangles between points that are in another place in each frame. After it:
 * for each point u and v (16 bits, 1/65536 of the texture); for each triangle its three points,
 * clockwise as seen from the front, and 0 (16 bits); for each frame and each point x, y, z
 * and which way it faces (8 bits, a number in pgfx_normals.h; 255: no way). A point is at from + size * what the frame says. */
typedef struct {
    uint16_t points,tris,frames; /* points: at most G3D_POINTS */
    uint8_t texture,zero;
    float size[3],from[3];/* units */
    float fine;           /* texels in a square unit */
} g3d_model;
typedef struct { uint16_t w,h; int16_t left,up; } g3d_picture; /* before its pixels, 255: nothing; 32 pixels are a unit; from the middle to its corner */
/* Angles: 65536 is a full turn. Position: 1/65536 units. x right, y up, z ahead. */
typedef struct { int32_t pos[3]; uint16_t yaw,pitch,roll; uint8_t mesh,shown; } g3d_place;
_Static_assert(sizeof(g3d_header)==48&&sizeof(g3d_face)==24&&sizeof(g3d_mesh)==16&&sizeof(g3d_texture)==8&&sizeof(g3d_place)==20&&sizeof(g3d_wall)==72&&sizeof(g3d_model)==36&&sizeof(g3d_spots)==24&&sizeof(g3d_node)==44&&sizeof(g3d_leaf)==12&&sizeof(g3d_map)==40&&sizeof(g3d_group)==16&&sizeof(g3d_below)==12,"scene layout");

typedef struct {          /* a triangle or a wall on the screen */
    float w[3],u[3],v[3],l[3]; /* 1/z, and texture and light times 1/z: per x, per y, at 0,0 */
    float fold;           /* texels per pixel, squared, is this times z^3 */
    uint8_t y0,y1,texture;
    uint8_t near;         /* larger: nearer */
    uint16_t corners;
    uint8_t need;         /* a bit for each size of the texture that it shows; 0: not known yet */
    uint8_t more;         /* so many words after its corners, for lights: see wall_lights() */
    uint16_t at[][2];     /* x and y, 1/128 pixels; clockwise */
} g3d_flat;
_Static_assert(sizeof(g3d_flat)==60,"flat");

typedef struct { int16_t x,y;uint16_t z,u,v;uint8_t light,zero; } g3d_spot; /* a point of a thing on the screen: 1/16 pixels, 1/z */
typedef struct {          /* a thing on the screen */
    const g3d_spot *spot;
    const uint32_t *tri;  /* its three spots, 9 bits each; the first strip, 4 bits; 1 if it goes on in the next */
    uint16_t tris;
    uint8_t texture,level;/* which, and how often halved */
    uint8_t held;         /* in front of the eye */
} g3d_shown;

typedef struct { int16_t x,y;uint16_t z;uint8_t color,size; } g3d_dot;
typedef struct { const g3d_picture *p;float x,y,scale;uint16_t z; } g3d_sprite; /* its corner on the screen, pixels for one of it */

typedef struct gfx_3d {
    uint8_t on;           /* the memory is ours; the surface has no picture */
    uint8_t ready;        /* a scene that has been checked */
    uint8_t wanted;       /* a camera has come: draw */
    uint8_t live;         /* do not wait for the monitor */
    g3d_place camera,object[G3D_OBJECTS];
    float focus;          /* pixels */
    float half;           /* the row with what is straight ahead; the picture ends twice as far down */
    unsigned tris,dropped;/* of the last picture, walls too; dropped: no memory for them */
    uint8_t *flats;uint32_t flats_size,flats_end; /* memory for them, g3d_flat one after the other */
    uint16_t *order;      /* near ones first: where in flats, in words */
    const g3d_map *map;   /* or NULL */
    const uint32_t *groups;/* how many g3d_group, and those; or NULL */
    uint32_t laid;        /* a bit for each strip that is all covered and in the picture already */
    const uint16_t *still;/* the walls that do not move */
    int32_t leaf;         /* where the camera was; -1: g3d_seen is not right */
    uint8_t sway;         /* the picture that is ready does; and what is on it is not in it yet */
    uint32_t sway_time;
    uint16_t listed;      /* how much of the list is for this picture; with G3D_FIND of G3D_SHORT, until it is drawn */
    uint8_t drawing;      /* from the camera command until the picture is drawn */
    uint8_t how;          /* the other flags of CAMERA */
    float eye[3][3],from[3];/* for the walls: where x, y and z of the camera point to, and where it is */
    uint32_t wall,walls,walls_done; /* the next wall in the list, how many, how many are done; for both cores */
    uint32_t finding;     /* there may be more of them */
    uint32_t thing,things,things_done; /* the same for the things */
    uint16_t thing_at[G3D_THINGS]; /* where in the list */
    g3d_shown *shown;uint32_t shown_end,shown_size,room_end; /* and what is ready to draw; the end of the memory in use, from flats; and in G3D_ROOM */
    const uint32_t *models,*pictures;/* of a level; NULL: no pictures */
    const g3d_fx *fx;     /* NULL: nothing moves by itself */
    g3d_dot *dot;g3d_sprite *sprite;uint16_t dots,sprites; /* of this picture */
    struct { uint32_t two,split,arrived,done,when;uint8_t bad,part; } share; /* two: both cores draw the triangles of the PC. See pgfx_tri.c */
    uint32_t (*clock)(void);/* microseconds; NULL: none */
    uint16_t walls_us,sort_us,wait_us,things_us; /* of drawing: the walls; order and textures; the things' corners; for the other core at the end */
    uint32_t strip,strips;/* the next strip to draw, and how many are done; for both cores */
    uint32_t row,rows;    /* the same for the rows that go to the monitor */
    gfx_out *out;        /* where to */
    uint32_t frames,draw_us,frame_us; /* set by who calls g3d_draw */
    uint8_t *large;uint32_t large_size; /* the PSRAM, 8 aligned; set at the start, 0 if there is none */
    const uint8_t *base;  /* the scene */
    const g3d_texture *textures;const uint8_t *light; /* of the scene, or their copies */
    const uint32_t *world;/* the walls of a level, or NULL */
    struct g3d_kept *kept;/* which textures are in the fast memory; NULL: none have to be */
    uint8_t flags;        /* of SCENE */
    uint32_t copied;      /* bytes of textures, for the last picture */
    uint8_t tri;          /* triangles of the PC (pgfx_tri.h) are on */
    gfx_out *(*swap)(int show); /* 1: the picture that they were drawn to goes to the monitor. Where to draw now, waits until that is free */
} gfx_3d;

void g3d_start(gfx_3d *g); /* before the other core may call g3d_help */
/* Part of a block of format GFX_MEMORY. */
uint8_t g3d_write(gfx_3d *g,gfx_screen *v,gfx_surface *s,uint32_t at,const uint32_t *data,unsigned n);
int g3d_room(const gfx_3d *g,uint32_t at,uint32_t n); /* is there memory for n bytes at this address */
/* Triangles of the PC wait in the last part of the large memory until they are drawn (daughter/turns.c), so that is not for textures. */
enum { G3D_WAITING=64, G3D_WAITING_SIZE=G3D_WAITING*704 };
static inline uint32_t g3d_free(const gfx_3d *g){return g->large_size>G3D_WAITING_SIZE?g->large_size-G3D_WAITING_SIZE:0;}
/* GFX_3D_SCENE, GFX_3D_OBJECT, GFX_3D_CAMERA, GFX_3D_MEMORY and GFX_3D_READ; reply gets *replylen bytes. */
uint8_t g3d_command(gfx_3d *g,gfx_screen *v,gfx_surface *s,uint8_t op,const uint8_t *p,unsigned len,uint8_t *reply,uint8_t *replylen);
/* Another drawing command follows: gives it a black surface. 1 if it was on. */
int g3d_leave(gfx_3d *g,gfx_surface *s);
void g3d_draw(gfx_3d *g,gfx_screen *v,gfx_surface *s);                       /* the picture, in our memory */
void g3d_help(gfx_3d *g,gfx_screen *v,gfx_surface *s);                       /* the other core does a part of drawing and showing it, if there is any */
/* And to the monitor: these rows of it; or from this one on, with the help of the other core. */
void g3d_rows(const gfx_3d *g,const gfx_screen *v,const gfx_surface *s,gfx_out *out,unsigned y0,unsigned y1);
void g3d_show(gfx_3d *g,const gfx_screen *v,const gfx_surface *s,gfx_out *out,unsigned y);
#endif
