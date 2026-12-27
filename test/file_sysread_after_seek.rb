# a seek leaves nothing of the buffer: File#sysread then reads the file, and pos follows it
require "tmpdir"
path = File.join(Dir.tmpdir, "file_sysread_after_seek_#{Process.pid}")
def show(l) = puts("#{l}: #{(yield).inspect}")
f = File.open(path, "w+")
f.write("abc\n")
f.rewind
f.read
f.rewind
f.syswrite("ABC")
f.rewind
show("sysread 2") { f.sysread(2) }
buf = +"old"
f.rewind
show("readpartial 2") { f.readpartial(2, buf) }
f.rewind
show("sysread 9 buf") { f.sysread(9, buf) }
f.rewind
show("sysread 9") { f.sysread(9) }
f.rewind
show("read") { f.read }
f.close
# no syswrite: a buffered read, then a rewind and a long sysread
File.write(path, "x" * 10_000)
f = File.open(path)
f.gets("x")
f.rewind
show("sysread 10000 after rewind") { f.sysread(10_000).size }
f.rewind
f.read(10)
f.seek(5)
show("sysread 10000 after seek") { f.sysread(10_000).size }
f.close
# another writer changes the file between two reads
File.write(path, "one")
f = File.open(path)
show("first") { f.read }
File.write(path, "two!")
f.rewind
show("after rewind") { f.read }
File.write(path, "3")
f.seek(0)
show("after seek") { f.read }
f.close
File.delete(path)
File.write(path, (0...10_000).map { |i| (97 + i % 26).chr }.join)
f = File.open(path)
show("sys") { f.sysread(3) }
show("pos") { f.pos }
show("sys2") { f.sysread(9000).size }
show("pos2") { f.pos }
show("read") { f.read(5) }
show("pos3") { f.pos }
f.rewind
show("gets") { f.read(4) }
f.rewind
show("long") { f.sysread(9000).size }
show("pos4") { f.pos }
show("read4") { f.read(5) }
show("rest") { f.read.size }
show("eof") { f.eof? }
show("err") { f.sysread(4) rescue $!.class }
f.rewind
f.read(10)
f.seek(-4, IO::SEEK_CUR)
show("long2") { f.sysread(6000).size }
show("pos5") { f.pos }
f.rewind
f.read(10)
f.rewind
buf = +""
show("part") { f.sysread(10_000, buf).size }
show("same") { buf == File.read(path) }
f.close
f = File.open(path, "r+")
f.read(4)
f.rewind
f.sysread(8000)
f.write("ZZ")
f.flush
show("wrote") { File.read(path).index("ZZ") }
f.close
File.delete(path)
# a write after such a read goes where the read ended
File.write(path, "a" * 9000)
f = File.open(path, "r+")
f.read(4)
f.rewind
f.sysread(8000)
f.syswrite("YY")
show("syswrote") { [File.read(path).index("YY"), f.pos, f.sysread(3)] }
f.close
File.delete(path)
# the position after a rewind with nothing held, in each mode
File.write(path, "0123456789" * 1000)
%w[r r+ a+].each do |mode|
  f = File.open(path, mode)
  f.rewind
  a = f.sysread(5)
  f.rewind
  b = f.sysread(7)
  c = f.pos
  f.seek(100)
  d = [f.sysread(9), f.pos, f.read(2), f.pos, f.getc, f.pos]
  f.seek(-3, IO::SEEK_END)
  d << f.sysread(3) << f.pos << f.eof?
  f.seek(20)
  d << f.readpartial(4) << f.pos << f.gets("9") << f.pos
  show(mode) { [a, b, c, *d] }
  if mode != "r"
    f.seek(30)
    f.write("tail")
    show("after write") { f.rewind; f.sysread(4) }
    f.seek(0, IO::SEEK_END)
    show("end") { f.pos }
  end
  f.close
end
File.delete(path)
