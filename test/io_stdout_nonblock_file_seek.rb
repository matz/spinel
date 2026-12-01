# STDOUT reopened onto a regular file whose descriptor is O_NONBLOCK: a bare
# print after STDOUT.seek goes to the offset the seek set, and a relative
# seek and STDOUT.pos count the bytes a bare print and puts wrote.
require "tmpdir"
F_GETFL = 3
F_SETFL = 4
O_NONBLOCK = RUBY_PLATFORM.include?("linux") ? 0x800 : 4
path = File.join(Dir.tmpdir, "sp_stdout_nb_seek_#{$$}.txt")
save = STDOUT.dup
f = File.open(path, "w")
STDOUT.reopen(f)
STDOUT.fcntl(F_SETFL, STDOUT.fcntl(F_GETFL) | O_NONBLOCK)
print "ab"
STDOUT.seek(0)
print "x"
STDOUT.seek(0, IO::SEEK_CUR)
print "y"
STDOUT.seek(1, IO::SEEK_CUR)
puts "z"
a = STDOUT.pos
STDOUT.write("W")
print "q"
b = STDOUT.pos
STDOUT.flush
STDOUT.reopen(save)
f.close
p [a, b, File.binread(path)]
File.delete(path)
