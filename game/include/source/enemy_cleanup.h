#ifndef ENEMY_CLEANUP_H
#define ENEMY_CLEANUP_H

// The helper name and this shared header placement are inferred.
template <class T> static inline void ccDeleteEnemyResource(T* p)
{
    if (p) {
        delete p;
    }
}

#endif
