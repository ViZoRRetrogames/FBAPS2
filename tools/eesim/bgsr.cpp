#include "../app2/gsrender.cpp"
UINT32 bgsr_setup(UINT32 p){ GSGLOBAL g; g.CurrentPointer=p; return gsr_vram_setup(&g); }
