# #sysread and #sysseek work on the descriptor, so they refuse a stream whose
# buffer holds bytes a line or byte read left there, and say nothing of it
# after a read(n), a readpartial or a seek, which leave no such buffer.
require "stringio"
require "tmpdir"

PATH = File.join(Dir.tmpdir, "spinel_io_sysread_buffered_#{$$}")

def t(label)
  r = yield
  puts "#{label}: #{r.inspect}"
rescue IOError, SystemCallError, ArgumentError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

def file(mode = "r+")
  File.binwrite(PATH, "abc\ndef\nghi\n")
  File.open(PATH, mode)
end

def pipe
  r, w = IO.pipe
  w << "abcdef\nxyz"
  w.close
  r
end

# a pipe
t("getc") { r = pipe; [r.getc, r.sysread(1)] }
t("gets") { r = pipe; r.gets; r.sysread(1) }
t("eof?") { r = pipe; r.eof?; r.sysread(1) }
t("ungetc") { r = pipe; r.ungetc("z"); r.sysread(1) }
t("getc, read") { r = pipe; r.getc; r.read(2); r.sysread(1) }
t("read") { r = pipe; r.read(2); r.sysread(1) }
t("readpartial") { r = pipe; r.readpartial(2); r.sysread(1) }
t("drained") { r = pipe; r.getc; r.readpartial(100); r.sysread(1) }
t("sysseek") { r = pipe; r.getc; r.sysseek(0) }
t("the bytes stay") { r = pipe; r.getc; begin; r.sysread(2); rescue IOError; end; r.read }

# a file
t("file gets") { f = file; f.gets; f.sysread(3) }
t("file gets, r") { f = file("r"); f.gets; f.sysread(3) }
t("file getbyte") { f = file; f.getbyte; f.sysread(3) }
t("file eof?") { f = file; f.eof?; f.sysread(3) }
t("file each_line") { f = file; f.each_line { break }; f.sysread(3) }
t("file gets, read") { f = file; f.gets; f.read(1); f.sysread(3) }
t("file gets, read to the end") { f = file; f.gets; f.read(8); f.sysread(3) }

# a read(n) leaves no buffer, and a read after it makes one
t("file read") { f = file; f.read(2); f.sysread(3) }
t("file read, read") { f = file; f.read(2); f.read(1); f.sysread(3) }
t("file read, gets") { f = file; f.read(2); f.gets; f.sysread(3) }
t("file read, eof?") { f = file; f.read(2); f.eof?; f.sysread(3) }
t("file read, getc, ungetc") { f = file; f.read(2); f.ungetc(f.getc); f.sysread(3) }
t("file read, ungetc") { f = file; f.read(2); f.ungetc("z"); f.sysread(3) }
t("file read, ungetc, getc") { f = file; f.read(2); f.ungetc("z"); f.getc; f.sysread(3) }
t("file read, a long sysread") do
  File.binwrite(PATH, "0123456789" * 1000)
  f = File.open(PATH)
  f.read(2)
  [f.sysread(9000).size, f.pos]
end

# a line read past the buffer fills another
def long_line
  File.binwrite(PATH, "x" * 4097 + "\n" + "y" * 8190)
  f = File.open(PATH)
  f.read(2)
  f.ungetc("z")
  f
end
t("read, ungetc, a long gets") { f = long_line; f.gets; f.sysread(1) }
t("read, ungetc, a long gets, sysseek") { f = long_line; f.gets; f.sysseek(0) }
t("read, ungetc, gets to a limit") { f = long_line; f.gets("\n\n", 4099); f.sysread(1) }

# a file reopened as a pipe
t("read, reopen, getc") { f = file; f.read(11); f.reopen(r = pipe); f.getc; f.sysread(1) }
t("read, reopen") { f = file; f.read(11); f.reopen(r = pipe); f.sysread(1) }
def short_pipe
  r, w = IO.pipe
  w << "XY"
  w.close
  r
end
t("read, reopen, getc, one left") { f = file; f.read(11); f.reopen(r = short_pipe); f.getc; f.sysread(1) }

# what lets go of the buffer
t("seek") { f = file; f.gets; f.seek(1); f.sysread(3) }
t("rewind") { f = file; f.gets; f.rewind; f.sysread(3) }
t("pos") { f = file; f.gets; f.pos; f.sysread(3) }
t("flush") { f = file; f.gets; f.flush; f.sysread(3) }
t("write") { f = file; f.gets; f.write("Z"); f.sysread(3) }
t("flock") { f = file; f.gets; f.flock(File::LOCK_UN); f.sysread(3) }
t("flock, r") { f = file("r"); f.gets; f.flock(File::LOCK_UN); f.sysread(3) }
t("flock writes") { f = file("w"); f.write("12"); f.flock(File::LOCK_UN); File.read(PATH) }

# syswrite goes where the last read ended
t("syswrite") { f = file; f.gets; f.syswrite("XY"); r = f.sysread(2); f.close; [r, File.read(PATH)] }

# sysseek
t("sysseek gets") { f = file; f.gets; f.sysseek(0) }
t("sysseek gets, bad offset") { f = file; f.gets; f.sysseek(-5) }
t("sysseek keeps the place") { f = file; f.gets; begin; f.sysseek(0); rescue IOError; end; [f.pos, f.gets] }
t("sysseek read") { f = file; f.read(2); [f.sysseek(1, IO::SEEK_CUR), f.sysread(2)] }
t("sysseek at the end") { f = file; f.each_line { }; [f.sysseek(4), f.sysread(3)] }
t("sysseek after seek") { f = file; f.gets; f.seek(0); [f.sysseek(4), f.sysread(3)] }

# an output buffer, and the counts that are answered first
t("buffer") { f = file; f.gets; b = +"keep"; begin; f.sysread(20, b); rescue IOError => e; [e.message, b]; end }
t("buffer, read") { f = file; f.read(2); b = +"keep"; [f.sysread(3, b), b] }
t("zero") { f = file; f.gets; f.sysread(0) }
t("zero, buffer") { f = file; f.gets; f.sysread(0, +"keep") }
t("negative") { f = file; f.gets; f.sysread(-1) }

# a boxed receiver, a send and a Method
def boxed(x, n, b) = x.sysread(n, b)
t("boxed buffer") { [file, StringIO.new("abcd")].map { |x| x.getc; begin; boxed(x, 2, +"k"); rescue IOError => e; e.message; end } }
t("boxed") { [file, StringIO.new("abcd")].map { |x| x.getc; begin; x.sysread(2); rescue IOError => e; e.message; end } }
t("send") { f = file; f.gets; f.send(:sysread, 2) }
t("method") { f = file; f.gets; f.method(:sysread).call(2) }
t("splat") { f = file; f.gets; a = [2, 0]; f.sysseek(*a) }

File.delete(PATH)
