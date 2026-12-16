# readpartial, sysread and read_nonblock with a length keep the given
# buffer's own encoding, as CRuby's do; without a buffer they answer BINARY.
require "stringio"

def show(label, buf) = puts("#{label}: #{buf.inspect} #{buf.encoding}")

%w[readpartial sysread read_nonblock].each do |m|
  u = +"old"
  b = "old".b
  io = StringIO.new("héllo")
  r = case m
      when "readpartial" then io.readpartial(3, u)
      when "sysread" then io.sysread(3, u)
      else io.read_nonblock(3, u)
      end
  show("#{m} utf8", u)
  p r.equal?(u)
  case m
  when "readpartial" then io.readpartial(2, b)
  when "sysread" then io.sysread(2, b)
  else io.read_nonblock(2, b)
  end
  show("#{m} binary", b)
end

# at the end the buffer is emptied and keeps its encoding
io = StringIO.new("ab")
io.read
u = +"zz"
begin
  io.readpartial(3, u)
rescue EOFError
  show("eof utf8", u)
end
b = "zz".b
p io.read_nonblock(3, b, exception: false)
show("eof binary", b)

# a zero length empties the buffer the same way
u = +"zz"
StringIO.new("abc").sysread(0, u)
show("zero", u)

# without a buffer, BINARY
p StringIO.new("abc").readpartial(2).encoding

# through a value that may be a File or a StringIO
def rd(io, buf) = io.readpartial(4, buf)
path = "/tmp/spinel_sio_enc_#{Process.pid}.txt"
File.write(path, "file data")
[StringIO.new("sio data"), File.open(path)].each do |io|
  u = +""
  rd(io, u)
  show(io.class.to_s, u)
  io.close
end
File.delete(path)
