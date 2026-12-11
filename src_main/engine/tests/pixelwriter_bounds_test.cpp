#include "pixelwriter.h"
#include <assert.h>
int main() {
 unsigned char bytes[8] = {0, 0x7d, 0x7d, 0x7d, 0x7d, 0x7d, 0x7d, 0x7d};
 CPixelWriter p; p.SetPixelMemory(IMAGE_FORMAT_A8, bytes, 1); p.WritePixel(1,2,3,0x55);
 assert(bytes[0] == 0x55 && bytes[1] == 0x7d);
 p.SetPixelMemory(IMAGE_FORMAT_BGR565, bytes, 2); p.WritePixel(255,255,255,255); assert(bytes[2] == 0x7d);
 p.SetPixelMemory(IMAGE_FORMAT_BGR888, bytes, 3); p.WritePixel(1,2,3,255); assert(bytes[3] == 0x7d);
 p.SetPixelMemory(IMAGE_FORMAT_BGRA8888, bytes, 4); p.WritePixel(1,2,3,4); assert(bytes[4] == 0x7d);
 return 0;
}
