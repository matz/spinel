# warn with a to_s whose text holds a NUL: every byte is written, and one newline ends it
require "stringio"
class T
  def initialize(s) = @s = s
  def to_s = @s
end
r, w = IO.pipe
$stderr = w
warn(T.new("a\0b\n"))
warn(T.new("a\0b"))
warn(T.new("a\n\0"))
warn(T.new("\0"))
warn(T.new(""))
warn([T.new("c\0d\n"), "e\0"])
warn("f\0g\n")
$stderr = STDERR
w.close
p r.read
$stderr = StringIO.new
warn(T.new("a\0b\n"))
warn(T.new("a\0b"))
warn(T.new("a\n\0"))
s = $stderr.string
$stderr = STDERR
p s
