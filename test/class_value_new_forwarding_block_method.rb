# An object built by `new` on a class value that may be nil, whose method
# forwards its block: the call dispatches on the boxed object and runs the
# method.
def id(v) = v

class Sink
  def initialize = @lines = []
  def bare(msg) = @lines << "bare #{msg}"
  def each_line(&b) = @lines.each(&b)
  def lines = @lines
end

class Relay
  def initialize(s) = @s = s
  def go(method, *args, **kwargs, &block) = id(@s).send(method, *args, **kwargs, &block)
  def size_of(m, &b) = @s.send(m, &b)
end

s = Sink.new
r = (k = Relay; k = nil if ARGV.size > 99; k).new(s)
r.go(:bare, "x")
r.go(:bare, "y")
p s.lines
r.go(:each_line) { |l| puts l }
q = (k2 = Relay; k2 = nil if ARGV.size > 99; k2).new("abc")
p q.size_of(:size)
