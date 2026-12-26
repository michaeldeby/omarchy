#define main keyboard_main
#include "main.c"
#undef main
#include "keyboard.c"
#include <xkbcommon/xkbcommon.h>

// Independently look up every character with the actual XKB library. A
// correct label alone does not mean the target application receives it.
static int check_glyphs(void) {
    struct xkb_context *ctx=xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!ctx) return 1;
    char *desc=malloc(strlen(keymaps[0])+64);
    if (!desc) return 1;
    sprintf(desc,keymaps[0],0u,0u);
    struct xkb_keymap *map=xkb_keymap_new_from_string(ctx,desc,
        XKB_KEYMAP_FORMAT_TEXT_V1,XKB_KEYMAP_COMPILE_NO_FLAGS);
    free(desc);
    if (!map) return 1;
    struct xkb_state *state=xkb_state_new(map);
    if (!state) return 1;
    int failed=0;
    for (size_t i=0;i<countof(glyphs);i++) {
        uint32_t mods=0,group=0;
        uint32_t code=latin_glyph(glyphs[i],&mods,&group);
        xkb_state_update_mask(state,mods,0,0,0,0,group);
        uint32_t got=xkb_state_key_get_utf32(state,code+8);
        if (code==KEY_COMPOSE || got!=glyphs[i]) {
            fprintf(stderr,"XKB U+%04X became U+%04X at code %u, group %u\n",glyphs[i],got,code,group);
            failed=1;
        }
    }
    xkb_state_unref(state);
    xkb_keymap_unref(map);
    xkb_context_unref(ctx);
    if (!failed) printf("OK %zu XKB characters for accents, punctuation and Compose\n",countof(glyphs));
    return failed;
}

// Fail as an ordinary test error, without a desktop crash notification.
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"%s at %d px (split=%d): %s failed\n", l->name,w,thumbs,#expr); \
    return 1; \
} } while (0)
int main(void) {
    split_mode = getenv("WVKBD_SPLIT") != NULL;
    bool targets = getenv("WVKBD_TARGETS") != NULL;
    if (!targets && !split_mode && check_glyphs()) return 1;
    for (int i=0;i<4;i++) for (int tweak=-1;tweak<=1;tweak++) {
        int ids[] = {Full, Special, Landscape, LandscapeSpecial};
        int w=(i<2?800:1280)+tweak, h=i<2?324:274;
        int thumbs=split_mode && i>=2;
        struct layout *l = &layouts[ids[i]];
        bool fn=ids[i]==Special || ids[i]==LandscapeSpecial;
        int shifts=0, euro=0;
        int shown[128]={0};
        keyboard.layout=l;
        keyboard.w=w;
        keyboard.h=h;
        int n=0, min=w, space=0, mics=0, up=-1, down=-1;
        struct key *bars[2]={NULL,NULL};
        kbd_init_layout(l,w,h);
        for (struct key *k=l->keys;k->type!=Last;k++) {
            if (k->type==EndRow || k->type==SplitGap || k->type==Pad || !k->w) continue;
            n++;
            if (k->code==KEY_SPACE) {
                CHECK(space<2);
                bars[space++]=k;
            }
            CHECK(k->code!=KEY_COPY && k->code!=KEY_PASTE);
            CHECK(strcmp(k->label,"Copy") && strcmp(k->label,"Paste"));
            CHECK(k->type!=Mod || k->code!=CapsLock);
            if (is_shift(k)) shifts++;
            if (strlen(k->label)==1 && (unsigned char)k->label[0]<128) {
                unsigned char c=k->label[0];
                shown[c]++;
                if (fn) {
                    CHECK(ispunct(c) && k->type==Code && k->reset_mod);
                    CHECK(!strcmp(k->label,k->shift_label));
                }
            }
            if (!strcmp(k->label,"€")) euro++;
            if (k->code==KEY_UP) up=2*k->x+k->w;
            if (k->code==KEY_DOWN) down=2*k->x+k->w;
            if (k->type==Dictate) mics++;
            if (k->w<min) min=k->w;
            CHECK(k->x+k->w<=w && k->y+k->h<=h);
            CHECK(kbd_get_key(&keyboard,k->x+k->w/2,k->y+k->h/2)==k);
            CHECK(k->w>=48 && k->h>=48);
            if (targets && !tweak)
                printf("%s\t%s\t%u\t%u\n",l->name,k->label,k->x+k->w/2,k->y+k->h/2);
        }
        CHECK(shifts==2);
        for (int c='0';c<='9';c++) CHECK(shown[c]==!fn);
        if (fn) {
            CHECK(euro==1);
            for (int c=33;c<=126;c++) if (ispunct(c)) CHECK(shown[c]==1);
        }
        CHECK(space==(thumbs ? 2:1));
        CHECK(mics==1);
        const int start=bars[0]->x, end=bars[space-1]->x+bars[space-1]->w;
        // The middle third belongs to Space. Pixel rounding may change the
        // centre by at most half a logical pixel. Both thumb keys mirror.
        CHECK(abs(start+end-w)<=1);
        CHECK(up>0 && down>0 && abs(up-down)<=2);
        if (thumbs) {
            CHECK(bars[0]->w==bars[1]->w);
            CHECK(bars[0]->x+bars[0]->w<w/2 && bars[1]->x>w/2);
        } else {
            CHECK(abs(start*3-w)<=2 && abs(end*3-2*w)<=2);
            CHECK(kbd_get_key(&keyboard,w/2,bars[0]->y+bars[0]->h/2)==bars[0]);
        }
        if (!targets && !tweak) printf("%s: %d targets, minimum %d x %u, %d space(s), centre %.1f of %d, width %u\n",
            l->name,n,min,l->keyheight,space,(start+end)/2.,w,bars[0]->w);
    }
}
