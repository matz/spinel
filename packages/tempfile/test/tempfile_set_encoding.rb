# set_encoding and the other methods of the File that a Tempfile forwards
require "tempfile"

t = Tempfile.new(["probe", ".bin"])
t.set_encoding(Encoding::BINARY)
p t.external_encoding == Encoding::BINARY
t.write("abc\n")
t.rewind
p t.read.encoding == Encoding::BINARY
t.set_encoding("UTF-8", nil)
p t.external_encoding == Encoding::UTF_8
p t.fdatasync
p t.flock(File::LOCK_EX)
t.rewind
p t.syswrite("ABC")
t.rewind
p t.sysread(2)
buf = +"old"
t.rewind
p t.readpartial(2, buf), buf
t.rewind
p t.sysread(9, buf), buf
p t.pread(2, 1)
p t.pwrite("Z", 0)
p t.pread(3, 0)
p t.isatty, t.tty?
p t.lstat.size
p t.atime.class, t.ctime.class
def refused
  yield
rescue TypeError => e
  puts e.message
end
p t.pread(2, 1, buf), buf
p t.pread(2, 1, nil)
t.rewind
refused { t.readpartial(1, false) }
refused { t.sysread(1, false) }
refused { t.pread(1, 0, false) }
t.close!
