#include "ruby/ruby.h"

#define init(func, name) {	\
    extern void func(void);	\
    ruby_init_ext(name".so", func); \
}

void ruby_init_ext(const char *name, void (*init)(void));

void Init_ext(void)
{
    init(Init_continuation, "continuation");
    init(Init_etc, "etc");
    init(Init_fcntl, "fcntl");
    init(Init_io_nonblock, "io/nonblock");
    init(Init_io_wait, "io/wait");
    init(Init_monitor, "monitor");
    init(Init_objspace, "objspace");
    init(Init_pathname, "pathname");
    init(Init_rbconfig_sizeof, "rbconfig/sizeof");
    init(Init_socket, "socket");
    init(Init_stringio, "stringio");
    init(Init_strscan, "strscan");
}
