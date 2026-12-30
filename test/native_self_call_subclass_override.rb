# A method of a native class (StringIO, StringScanner) that calls another on
# self runs a subclass's own, as in any class.
require 'stringio'
require 'strscan'

class StringIO
  def twice(x) = [write(x), self.write(x)]
  def first_line = gets
end
class Marked < StringIO
  def write(*a) = super(*a.map { |x| "<#{x}>" })
  def gets(*a) = super&.upcase
  def both(x) = [syswrite(x), printf("%s", x)]
end
class Below < Marked
end
class Plain < StringIO
end
[Marked, Below, Plain, StringIO].each do |c|
  s = c.new
  p s.twice("k"), s.string
  p c.new("ab\ncd").first_line
end

# StringIO's own printf, syswrite and write_nonblock call write
s = Marked.new
p s.printf("%d-%s", 3, "a"), s.syswrite("y"), s.write_nonblock("n"), s.string
s = Below.new
p s.both("k"), s.string
[Below.new, Plain.new, StringIO.new].each do |o|
  o.syswrite("m")
  o.printf("%s", "n")
  o.write_nonblock("o")
  p o.string
end
s = Plain.new
p s.printf("%d", 1), s.syswrite("zz"), s.write_nonblock("yyy"), s.string

# sysread and readpartial call read; read_nonblock, each_line, each_char and
# each_byte read the String themselves
class Up < StringIO
  def gets(*a) = super&.upcase
  def getc = super&.upcase
  def getbyte = super&.succ
  def read(*a) = super&.upcase
end
u = Up.new("ab\ncd\nefgh")
p u.sysread(1), u.readpartial(2), u.read_nonblock(2)
u.rewind
p u.sysread
u.rewind
u.each_line { |l| p l }
u.rewind
p u.each_char.to_a.join, u.eof?
u.rewind
p u.each_byte.first(2)

class StringScanner
  def word = scan(/\w+/)
end
class Loud < StringScanner
  def scan(re) = super&.upcase
end
p Loud.new("ab cd").word, StringScanner.new("ab cd").word

# they pass their arguments on as they are, and raise where read answers nil
class Logged < StringIO
  def read(*a)
    p a
    super
  end
end
class Filled < StringIO
  def read(n, buf)
    super(n, buf)
    buf.upcase!
    buf
  end
end
class Ended < StringIO
  def read(*a) = nil
end
def try
  p yield
rescue EOFError, ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
l = Logged.new("abcdefgh")
b = +"zz"
try { l.readpartial(2) }
try { l.sysread(2, b) }
try { l.sysread(0) }
try { l.sysread(-1) }
try { l.readpartial("x") }
try { l.readpartial(nil, b) }
try { l.sysread }
try { l.sysread(1, b) }
p b
b = +"zz"
r = Filled.new("abc").readpartial(2, b)
p b, r.equal?(b)
try { Ended.new("ab").sysread }
try { Ended.new("ab").readpartial(nil, b) }
try { Ended.new("ab").sysread(1, b) }
p b
