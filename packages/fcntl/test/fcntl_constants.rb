# Fcntl's constants with IO#fcntl, compared through what they mean rather
# than their numbers (each is the platform's value from <fcntl.h>).
require "fcntl"

p Fcntl::VERSION
p [Fcntl::F_GETFD, Fcntl::F_SETFD, Fcntl::F_GETFL, Fcntl::F_SETFL, Fcntl::FD_CLOEXEC,
   Fcntl::O_NONBLOCK, Fcntl::O_RDONLY, Fcntl::O_WRONLY, Fcntl::O_RDWR,
   Fcntl::O_CREAT, Fcntl::O_EXCL, Fcntl::O_TRUNC, Fcntl::O_APPEND, Fcntl::O_ACCMODE].all?(Integer)
p Fcntl::O_ACCMODE & Fcntl::O_RDWR == Fcntl::O_RDWR
p Fcntl::O_TRUNC == File::TRUNC, Fcntl::O_APPEND == File::APPEND, Fcntl::O_CREAT == File::CREAT
p Fcntl::O_NONBLOCK == File::NONBLOCK

f = File.open(__FILE__)
p f.fcntl(Fcntl::F_GETFL) & Fcntl::O_ACCMODE == Fcntl::O_RDONLY
fl = f.fcntl(Fcntl::F_GETFL)
f.fcntl(Fcntl::F_SETFL, fl | Fcntl::O_NONBLOCK)
p f.fcntl(Fcntl::F_GETFL) & Fcntl::O_NONBLOCK != 0
f.fcntl(Fcntl::F_SETFL, fl & ~Fcntl::O_NONBLOCK)
p f.fcntl(Fcntl::F_GETFL) & Fcntl::O_NONBLOCK == 0
f.fcntl(Fcntl::F_SETFD, Fcntl::FD_CLOEXEC)
p f.fcntl(Fcntl::F_GETFD) & Fcntl::FD_CLOEXEC != 0
f.close

# a constant the platform lacks is undefined; the Linux pipe-size commands
# are there on Linux
p Fcntl.const_defined?(:NO_SUCH_FLAG)
p RUBY_PLATFORM.include?("linux") ? Fcntl.const_defined?(:F_GETPIPE_SZ) && Fcntl.const_defined?(:F_SETPIPE_SZ) : true
