# 3D Shooting Gallery — OpenGL/C

A 3D shooting gallery game built with OpenGL and GLUT in C.

## Features
- DDA, Bresenham line algorithms & Midpoint Circle algorithm
- 2D Transformations (Translation, Rotation, Scaling, Reflection, Shear)
- 5 target types with combo system
- Grad-CAM style HUD with animated panels

## Build Instructions
**Compiler:** CodeBlocks / MinGW on Windows  
**Linker flags:** `-lglut32 -lopengl32 -lglu32`  
Requires: `glut32.dll` in `C:\Windows\System32\`

## Controls
| Key | Action |
|-----|--------|
| Mouse Move | Aim |
| Left Click | Shoot |
| R | Reload |
| P | Pause |
| ESC | Quit |
