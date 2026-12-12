# With $stdout reassigned, every bare output writes through it: display
# (with any receiver, or none), putc, and $stdout.write of a value that is
# no String; restoring STDOUT writes to the stream again.
require "stringio"

class Point
  def initialize(v) = @x = v
  def to_s = "P#{@x}"
  def show = (display; nil)
end

class Own
  def display = $stdout.write("own")
end

class Capture
  def initialize = @got = []
  def write(*a) = (@got.concat(a.map(&:to_s)); a.sum { |x| x.to_s.size })
  def got = @got
end

buf = StringIO.new
$stdout = buf
print "a"
puts "b"
p :c
printf("%s-", "e")
$stdout.write("f", 1)
$stdout.write(2)
$stdout.write(2.5)
$stdout.write(Point.new(0))
$stdout << "g" << 3
$stdout.print("h", 4)
"i".display
1.display
nil.display
[1].display
Point.new(1).display
Point.new(2).show
Own.new.display
[Point.new(3), Own.new, 5].each { |v| v.display }
r = putc "jk"
s = putc 76
$stdout = STDOUT
p buf.string, r, s

cap = Capture.new
$stdout = cap
7.display
Point.new(8).display
putc "m"
puts "n"
$stdout = STDOUT
p cap.got

print "o"
"p".display
Point.new(9).display
putc 10
