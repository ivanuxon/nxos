# Framebuffer terminal UI

The x86_64 framebuffer terminal uses a lightweight, freestanding TUI chrome:

- fixed NextOS/Horizon header with accent separator;
- reserved output area so scrolling does not overwrite the header/footer;
- fixed footer showing TTY and architecture;
- dark palette with blue accent and green session indicator.

This remains a headless CLI system. It is not a desktop environment or a window system.
The current built-in bitmap font remains 8x16 ASCII; Unicode shaping, ANSI escape parsing,
font scaling, and interactive panels are not part of this change.
