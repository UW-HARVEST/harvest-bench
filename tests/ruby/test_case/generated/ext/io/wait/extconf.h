#ifndef EXTCONF_H
#define EXTCONF_H
#define HAVE_RB_IO_WAIT 1
#define HAVE_SYS_IOCTL_H 1
#define FIONREAD_HEADER <sys/ioctl.h>
#define Init_wait Init_io_wait
#define Init_wait Init_io_wait
#define RUBY_EXPORT 1
#endif
