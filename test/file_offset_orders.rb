# the offset of a File over buffered reads, reads and seeks of the descriptor, ungetc and writes in turn
require "tmpdir"
path = File.join(Dir.tmpdir, "file_offset_orders_#{Process.pid}")
TEXT = "hello\nworld\nabc\n0123456789\n"
def step(f, op)
  case op
  when :seek then f.seek(6)
  when :cur then f.seek(2, IO::SEEK_CUR)
  when :sysseek then f.sysseek(4)
  when :syscur then f.sysseek(1, IO::SEEK_CUR)
  when :sysread then f.sysread(3)
  when :syswrite then f.syswrite("SY")
  when :read then f.read(3)
  when :gets then f.gets
  when :part then f.readpartial(5)
  when :getc then f.getc
  when :unget then f.ungetc("U")
  when :write then f.write("WR")
  when :rewind then f.rewind
  end
rescue EOFError => e
  e.class
end
orders = [
  %i[seek syscur part], %i[seek sysseek sysread], %i[sysseek sysread], %i[seek syscur sysread], %i[syswrite rewind sysread],
  %i[read write read], %i[getc write sysread], %i[gets write cur], %i[write unget gets], %i[write part syswrite],
  %i[read unget write], %i[seek unget write], %i[unget write], %i[getc unget syswrite], %i[write rewind part],
  %i[gets write part], %i[seek write read], %i[part write gets], %i[read cur write], %i[write seek sysread],
]
%w[r+ w+ a+].each do |mode|
  orders.each do |order|
    File.binwrite(path, TEXT)
    f = File.open(path, mode)
    if mode == "w+"
      f.write(TEXT)
      f.rewind
    end
    out = order.map { |op| step(f, op) }
    out << f.pos << f.read(4)
    f.close
    puts "#{mode} #{order.join(" ")}: #{out.inspect} #{File.binread(path).inspect}"
  end
end
# a seek, then a seek of the descriptor
File.write(path, "hello\nworld\nabc\n")
f = File.open(path)
f.seek(11)
f.sysseek(1, IO::SEEK_CUR)
p f.readpartial(8), f.sysseek(0, IO::SEEK_CUR), f.pos
f.seek(6)
f.sysseek(0)
p f.sysread(3), f.read(3), f.pos
f.close
File.delete(path)

# tell gives back what was read ahead, so a sysread after it is whole
path = File.join(Dir.tmpdir, "file_offset_tell_#{Process.pid}")
File.write(path, "abcdefg\n" * 1500)
f = File.open(path)
f.read(1)
f.sysseek(4095)
p f.eof?, f.tell
p f.sysread(1), f.sysread(4096).bytesize, f.tell
f.close
# more put back than was read
f = File.open(path, "r+")
f.rewind
f.ungetc("U")
p f.tell, f.read(3), f.tell
f.close
File.delete(path)

# sysseek raises on a refused seek (negative offset, invalid whence, pipe)
path = File.join(Dir.tmpdir, "file_offset_sysseek_#{Process.pid}")
File.write(path, "abcdef")
f = File.open(path)
f.read(1)
begin; f.sysseek(-1, IO::SEEK_SET); rescue => e; p [e.class, e.message.sub(path, "<path>")]; end
begin; f.sysseek(-10, IO::SEEK_CUR); rescue => e; p [e.class, e.message.sub(path, "<path>")]; end
begin; f.sysseek(0, 99); rescue => e; p [e.class, e.message.sub(path, "<path>")]; end
p [f.pos, f.sysseek(2, IO::SEEK_SET), f.sysseek(1, IO::SEEK_CUR), f.sysseek(-1, IO::SEEK_END), f.sysread(1)]
f.close
begin; f.sysseek(0); rescue => e; p [e.class, e.message]; end
File.delete(path)
r, w = IO.pipe
begin; r.sysseek(0); rescue => e; p [e.class, e.message]; end
begin; r.sysseek(0, IO::SEEK_CUR); rescue => e; p [e.class, e.message]; end
begin; w.sysseek(0); rescue => e; p [e.class, e.message]; end
r.close
w.close
