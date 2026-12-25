# warn of an Array that contains itself: CRuby writes [...] for the inner one.
require "stringio"
def text
  old = $stderr
  $stderr = StringIO.new
  yield
  $stderr.string
ensure
  $stderr = old
end
a = ["x"]
a << a
a << "y"
p text { warn(a) }
b = [1]
c = [2, b]
b << c
p text { warn(b) }
p text { warn(a, "last") }
p text { warn("up", a, uplevel: 0) }.sub(/\A.*?: warning/, "warning")
# the same Array twice, not inside itself, is written twice
d = [3]
p text { warn([d, d]) }
p text { warn([[], [[4]]]) }
class Sink
  attr_reader :got
  def initialize = @got = []
  def write(*s) = (@got.concat(s); s.sum(&:size))
end
old = $stderr
s = Sink.new
$stderr = s
warn(a)
warn(b, category: :experimental)
$stderr = old
p s.got
$stderr = $stdout
warn(a)
