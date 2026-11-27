#pragma once

#define FLAME_MAXROWS 12

void FLAME_Init(void);
void FLAME_InitShades(void);
void FLAME_Up(int ix, int iy, int width, int frame);
void FLAME_Down(int ix, int iy, int width, int frame);
void FLAME_UpF(float ix, float iy, int width, int frame);
void FLAME_DownF(float ix, float iy, int width, int frame);
int FLAME_GetRows(int up, int frame, int *top, int levels[FLAME_MAXROWS]);
