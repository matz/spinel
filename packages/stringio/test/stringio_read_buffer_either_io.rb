# readpartial / sysread / read_nonblock fill the caller's buffer, and run
# through a value that may be a File or a StringIO

require 'stringio'
buf = +""
r = StringIO.new("abcdef")
x = r.readpartial(3, buf)
p [buf, x.equal?(buf)]
r.sysread(2, buf)
p buf
y = r.read_nonblock(5, buf)
p [buf, y.equal?(buf)]
begin
  r.readpartial(1, buf)
rescue EOFError
  p buf
end
def rd(io, b) = io.readpartial(4, b)
f = File.open(__FILE__)
b2 = +""
[StringIO.new("xyz12345"), f].each { |io| rd(io, b2); p b2 }
def rd(io) = io.readpartial(3)
def rs(io) = io.sysread(3)
def rn(io) = io.read_nonblock(3)
f = File.open(__FILE__)
[StringIO.new("xyz12345"), f].each { |io| p rd(io); p rs(io); p rn(io) }
def fill(io, b) = io.read_nonblock(2, b)
b = +""
[f, StringIO.new("qq")].each { |io| fill(io, b); p b }
