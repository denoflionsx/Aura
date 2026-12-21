#ifndef NEW_YEAR_H
#define NEW_YEAR_H

class ccEffChunk;

// New Year's over a root town's winter decorations (docs/desktop.md): confetti and fireworks. It
// watches the clock itself: nothing shows on other days.
class NEW_YEAR {
public:
    explicit NEW_YEAR(ccEffChunk* flake); // the decorations' soft white flake
    ~NEW_YEAR();
    void Draw();

private:
    struct Impl;
    Impl* impl;
};

#endif
