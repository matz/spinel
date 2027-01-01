require_relative "iobytes"
r, w = IO.pipe
w.write("a\0b\ncd")
w.close
p IOBytes.line(r).bytes
p r.lineno
p IOBytes.byte(r)
p IOBytes.push_byte(r, 255)
p IOBytes.byte(r)
p IOBytes.push_char(r, "xy")
p IOBytes.eof?(r)
p IOBytes.line(r)
p IOBytes.eof?(r)
p IOBytes.byte(r)
p IOBytes.line(r)
IOBytes.push_byte(r, "\0a")
p IOBytes.byte(r)
p IOBytes.byte(r)
IOBytes.push_char(r, 233)
p r.read.bytes
r.close
begin
  IOBytes.byte(r)
rescue IOError => e
  p e.message
end

r, w = IO.pipe
w.close
p IOBytes.push_byte(r, nil)
begin
  IOBytes.push_char(r, nil)
rescue TypeError => e
  p e.message
end
class Pushback
  def to_str = "ab"
end
p IOBytes.push_byte(r, Pushback.new)
p IOBytes.line(r)
r.close
# rb_io_gets ends a line at a newline whatever $/ holds
def piped(text = "a\nb\nc")
  r, w = IO.pipe
  w.write(text)
  w.close
  r
end
$/ = nil
p IOBytes.line(piped)
$/ = "b"
p IOBytes.line(piped)
$/ = "\n"
# an Integer that is no Fixnum
[2**62, -(2**62) - 1, 2**70, -(2**70) - 3].each do |n|
  r = piped
  IOBytes.push_byte(r, n)
  p IOBytes.byte(r)
  begin
    IOBytes.push_char(piped, n)
  rescue RangeError => e
    p e.class
  end
end
# the stream is checked before nil is taken
closed = piped
closed.close
_reader, writer = IO.pipe
[closed, writer].each do |io|
  IOBytes.push_byte(io, nil)
rescue IOError => e
  p e.message
end
# the stream is asked before the value is converted
[closed, writer].product([nil, 2**70]).each do |io, value|
  IOBytes.push_char(io, value)
rescue IOError => e
  p e.message
end
# a Bignum of a small value
[65, 233, -1].each do |n|
  r = piped
  IOBytes.push_byte(r, IOBytes.big(n))
  p IOBytes.byte(r)
  begin
    r = piped
    IOBytes.push_char(r, IOBytes.big(n))
    p IOBytes.byte(r)
  rescue RangeError => e
    p e.class
  end
end
