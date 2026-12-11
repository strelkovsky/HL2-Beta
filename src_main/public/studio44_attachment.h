#ifndef STUDIO44_ATTACHMENT_H
#define STUDIO44_ATTACHMENT_H

namespace StudioFormat
{
    // SE2007 mstudioattachment_t::flags: preserve position, align to world axes.
    const int ATTACHMENT_WORLD_ALIGN = 0x10000;

    inline void AlignAttachmentToWorld(int flags, float *matrix)
    {
        if (!(flags & ATTACHMENT_WORLD_ALIGN)) return;
        for (int row=0; row<3; ++row)
            for (int column=0; column<3; ++column)
                matrix[row*4+column]=(row==column) ? 1.0f : 0.0f;
    }
}
#endif
