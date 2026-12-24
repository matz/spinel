# warn with uplevel:, category: or a splat while $stderr can hold a program
# object with its own write: the text goes to that write in one call
require "stringio"
class Sink
  attr_reader :buf
  def initialize = @buf = []
  def write(*s) = (@buf << s; 1)
end
def with(err)
  old = $stderr
  $stderr = err
  yield
ensure
  $stderr = old
end
def short(s) = s.gsub(/^\S*\//, "")
def one(m) = warn(m, uplevel: 1)
def two(m) = deeper(m)
def deeper(m) = warn(m, uplevel: 2)
def side(x) = (puts "side #{x}"; x)
def opts(*msgs, category: :experimental) = warn(*msgs, category: category)
s = Sink.new
with(s) do
  p warn("zero", uplevel: 0)
  warn("a", "b", uplevel: 0)
  warn(["x", ["y"]], uplevel: 0)
  warn([], uplevel: 0)
  warn(side("first"), side(:second), nil, uplevel: 0)
  warn("cat", category: :experimental)
  warn(side("off"), category: :deprecated)
  Warning[:deprecated] = true
  warn("on", category: :deprecated)
  warn("both", uplevel: 0, category: :deprecated)
  Warning[:deprecated] = false
  cat = [:deprecated, :experimental].last
  warn("dynamic", category: cat)
  list = ["s1", "s2"]
  warn(*list)
  warn("head", *list, "tail")
  warn(*list, category: :experimental)
  none = list.first(0)
  warn(*none)
  warn(*none, category: :experimental)
  warn(category: :experimental)
  opts("fwd", "ed")
  opts("hidden", category: :deprecated)
  # the messages run ahead of the category, which is tested after them
  warn(side("msg"), side("msg2"), category: side(cat))
  begin
    warn(side("late"), category: [:nope, :deprecated].first)
  rescue ArgumentError => e
    p e.message
  end
  [nil, "deprecated", :experimental, :deprecated].each { |k| warn("cat #{k.inspect}", category: k) }
  begin
    warn("nul", category: "experimental\0x")
  rescue ArgumentError => e
    p e.message
  end
  $VERBOSE = nil
  warn(side("quiet"), uplevel: 0)
  warn(*list)
  $VERBOSE = false
  begin
    warn(side("bad"), category: :nope)
  rescue ArgumentError => e
    p e.message
  end
end
one("in the slot's stream") if ARGV.size > 5
$stderr = s
one("level one")
two("level two")
$stderr = STDERR
s.buf.each { |w| p w.map { |t| short(t) } }
io = StringIO.new
with(io) do
  warn("into sio", uplevel: 0)
  warn(*list = ["l1", "l2"], category: :experimental)
end
p short(io.string)
s2 = Sink.new
with(s2) { warn(($stderr = s; "moved"), uplevel: 0) }
p s2.buf.size, short(s.buf.last[0])
