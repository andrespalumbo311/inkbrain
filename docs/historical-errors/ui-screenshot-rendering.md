# UI Screenshot Rendering

| Error Class / Technical Challenge | Root Cause (Abstract) | Preventive Action / Architectural Pattern |
| :--- | :--- | :--- |
| **Standalone Mockup Renderer Diverging from Firmware C++ UI** | Maintaining a separate Python/ImageMagick mockup script (`tools/render_ui.py`) independent of the C++ firmware allowed documentation screenshots to drift in labels, controls, and theme coverage from the real ESP32-S3 UI. | Extract pure firmware drawing functions into hardware-agnostic headers (`ui_screens.h`) and compile them directly on host (`tools/sim/sim_screenshots.cpp` + FreeType2 shims) so documentation screenshots are pixel-for-pixel dumps of the real framebuffer. |
