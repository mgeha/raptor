#pragma once

extern int num_gshadows;
extern int num_shadows;

void SHADOW_Init(void);
void SHADOW_MakeShades(void);
void SHADOW_GAdd(int item, int x, int y, int px, int py);
void SHADOW_Add(int item, int x, int y, int px, int py);
void SHADOW_DisplayGround();
void SHADOW_DisplaySky(float yshift = 0.0f);
