// Partial MSL exception
#ifndef MSL_EXCEPTION_H
#define MSL_EXCEPTION_H

namespace std {
class exception {
public:
    exception()
    {
    }

    virtual ~exception()
    {
    }

    virtual const char* what() const
    {
        return "exception";
    }
};
}

#endif
