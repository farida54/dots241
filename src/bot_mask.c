#include "bot_mask.h"

int box_sides[NUM_BOXES][4];     /* the 4 line numbers around each box */
int line_boxes[NUM_LINES][2];    /* the 1 or 2 boxes next to each line */
int line_nboxes[NUM_LINES];
static int tables_ready = 0;

static int h_id(int r, int c) { return r * (DOT_COLS - 1) + c; }
static int v_id(int r, int c) { return NUM_H + r * DOT_COLS + c; }

static void init_tables(void) {
    if (tables_ready) return;
    for (int l = 0; l < NUM_LINES; l++) line_nboxes[l] = 0;
    for (int r = 0; r < BOX_ROWS; r++) {
        for (int c = 0; c < BOX_COLS; c++) {
            int b = r * BOX_COLS + c;
            box_sides[b][0] = h_id(r, c);        /* top    */
            box_sides[b][1] = h_id(r + 1, c);    /* bottom */
            box_sides[b][2] = v_id(r, c);        /* left   */
            box_sides[b][3] = v_id(r, c + 1);    /* right  */
            for (int s = 0; s < 4; s++) {
                int l = box_sides[b][s];
                line_boxes[l][line_nboxes[l]++] = b;
            }
        }
    }
    tables_ready = 1;
}

Mask board_mask(int h[DOT_ROWS][DOT_COLS - 1], int v[DOT_ROWS - 1][DOT_COLS]) {
    Mask m = 0;
    init_tables();
    for (int r = 0; r < DOT_ROWS; r++)
        for (int c = 0; c < DOT_COLS - 1; c++)
            if (h[r][c]) m |= BIT(h_id(r, c));
    for (int r = 0; r < DOT_ROWS - 1; r++)
        for (int c = 0; c < DOT_COLS; c++)
            if (v[r][c]) m |= BIT(v_id(r, c));
    return m;
}

int sides_drawn(Mask m, int b) {
    int n = 0;
    for (int s = 0; s < 4; s++) {
        if (m & BIT(box_sides[b][s])) n++;
    }
    return n;
}

/* how many boxes drawing line l (not drawn yet) would complete: 0, 1 or 2 */
int boxes_completed(Mask m, int l) {
    int n = 0;
    for (int i = 0; i < line_nboxes[l]; i++) {
        if (sides_drawn(m, line_boxes[l][i]) == 3) n++;
    }
    return n;
}
