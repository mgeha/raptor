#include <math.h>
#include <vector>
#include "gfxapi.h"
#include "gfx_record.h"

static std::vector<GFX_DRAWCMD> record;
static int recording;

/***************************************************************************
GFX_BeginRecord () - Starts a new command list; drawing with the float
                     functions records from now on
 ***************************************************************************/
void
GFX_BeginRecord(
    void
)
{
    record.clear();
    recording = 1;
}

/***************************************************************************
GFX_EndRecord () - Stops recording; the list stays until the next begin
 ***************************************************************************/
void
GFX_EndRecord(
    void
)
{
    recording = 0;
}

/***************************************************************************
GFX_IsRecording () - True while drawing is recorded
 ***************************************************************************/
int
GFX_IsRecording(
    void
)
{
    return recording;
}

/***************************************************************************
GFX_Record () - Appends a command
 ***************************************************************************/
void
GFX_Record(
    const GFX_DRAWCMD *cmd
)
{
    record.push_back(*cmd);
}

/***************************************************************************
GFX_GetRecord () - The recorded commands, in drawing order
 ***************************************************************************/
const GFX_DRAWCMD *
GFX_GetRecord(
    int *count             // OUTPUT: number of commands
)
{
    *count = (int)record.size();
    return record.empty() ? NULL : &record[0];
}

/***************************************************************************
GFX_Round () - Rounds a drawing position to whole pixels
 ***************************************************************************/
int
GFX_Round(
    float v
)
{
    return (int)floorf(v + 0.5f);
}

static void
AddCommand(
    int type,
    const char *pic,
    float x,
    float y
)
{
    GFX_DRAWCMD cmd = { type, pic, x, y, 0.0f, 0.0f, 0, 0 };

    record.push_back(cmd);
}

/***************************************************************************
GFX_PutSpriteF () - GFX_PutSprite at a float position
 ***************************************************************************/
void
GFX_PutSpriteF(
    char *pic,             // INPUT : sprite
    float x,               // INPUT : x position
    float y                // INPUT : y position
)
{
    if (recording)
        AddCommand(GCMD_SPRITE, pic, x, y);
    else
        GFX_PutSprite(pic, GFX_Round(x), GFX_Round(y));
}

/***************************************************************************
GFX_ShadeShapeF () - GFX_ShadeShape at a float position
 ***************************************************************************/
void
GFX_ShadeShapeF(
    int opt,               // INPUT : DARK or LIGHT
    char *pic,             // INPUT : sprite whose shape is shaded
    float x,               // INPUT : x position
    float y                // INPUT : y position
)
{
    if (!recording)
    {
        GFX_ShadeShape(opt, pic, GFX_Round(x), GFX_Round(y));
        return;
    }

    if (opt == LIGHT)
        AddCommand(GCMD_LIGHT, pic, x, y);
    else if (opt == DARK)
        AddCommand(GCMD_DARK, pic, x, y);
}

/***************************************************************************
GFX_LineF () - GFX_Line between float positions
 ***************************************************************************/
void
GFX_LineF(
    float x,               // INPUT : x start point
    float y,               // INPUT : y start point
    float x2,              // INPUT : x end point
    float y2,              // INPUT : y end point
    int color              // INPUT : palette color
)
{
    GFX_DRAWCMD cmd = { GCMD_LINE, NULL, x, y, x2, y2, color, 0 };

    if (recording)
        record.push_back(cmd);
    else
        GFX_Line(GFX_Round(x), GFX_Round(y), GFX_Round(x2), GFX_Round(y2), color);
}
