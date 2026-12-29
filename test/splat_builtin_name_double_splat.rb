# x.m(*a, **h) of a name some builtin has, beside a class whose own m takes a
# `**k`: the method gets the whole list, and a builtin gets no Hash for an
# empty one.
class Own
  def include?(*a, **k) = [:include?, a, k]
  def fetch(a, b = :d, **k) = [:fetch, a, b, k]
  def count(*a, need: 0, **k) = [:count, a, need, k]
  def delete(*a, **k, &b) = [:delete, a, k, b&.call]
  def sub(*a, **k, &b) = [:sub, a, k, b&.call]
end

def try(label)
  r = begin
    yield
  rescue ArgumentError, KeyError, IndexError => e
    e.class
  end
  puts "#{label} #{r.inspect}"
end

def inc(x, a, h) = x.include?(*a, **h)
def fwd(x, *a, **h) = x.include?(*a, **h)
def lead(x, a, h) = x.include?(0, *a, **h)
def pair(x, a, h) = x.include?(*a, z: 1, **h)
def fet(x, a, h) = x.fetch(*a, **h)
def cnt(x, a, h) = x.count(*a, **h)
def del(x, a, h, &b) = x.delete(*a, **h, &b)
def lit(x, a, h) = x.delete(*a, **h) { :lit }
def sb(x, a, h, &b) = x.sub(*a, **h, &b)
def sbl(x, a) = x.sub(*a) { :lit }
def none(x, a) = x.include?(*a, **nil)
def safe(x, a, h) = x&.include?(*a, **h)

own = Own.new
[[], [1], [1, 2], [1, 2, 3]].each do |a|
  [{}, { k: 2 }, { need: 3 }].each do |h|
    l = "#{a} #{h}"
    try("inc #{l}") { inc(own, a, h) }
    try("fwd #{l}") { fwd(own, *a, **h) }
    try("lead #{l}") { lead(own, a, h) }
    try("pair #{l}") { pair(own, a, h) }
    try("fetch #{l}") { fet(own, a, h) }
    try("count #{l}") { cnt(own, a, h) }
    try("delete #{l}") { del(own, a, h) }
    try("delete & #{l}") { del(own, a, h) { :blk } }
    try("delete {} #{l}") { lit(own, a, h) }
    try("sub #{l}") { sb(own, a, h) }
    try("sub & #{l}") { sb(own, a, h) { :blk } }
    try("safe #{l}") { safe(own, a, h) }
  end
  try("sub {} #{a}") { sbl(own, a) }
  try("none #{a}") { none(own, a) }
end

# a builtin
try("Array") { [inc([1, 2], [2], {}), inc([1, 2], [3], {}), fwd([1], 1), lead([0], [], {}), none([4], [4])] }
try("Array keywords") { [inc([1, { k: 2 }], [], { k: 2 }), pair([{ z: 1 }], [], {})] }
try("String") { [inc("abc", ["b"], {}), cnt("aab", ["a"], {}), del("aab", ["a"], {})] }
try("String sub") { [sb("aXa", ["a", "b"], {}), sb("aXa", ["a"], {}) { "c" }, sb("aXa", ["a", "b"], {}) { "c" }] }
try("Hash") { [inc({ 1 => 2 }, [1], {}), fet({ 1 => 2 }, [1], {}), fet({ 1 => 2 }, [5, :no], {})] }
try("fetch") { [fet([5, 6], [1], {}), fet([5, 6], [9, :no], {}), fet([5, 6], [9], { k: 1 })] }
try("fetch raises") { fet([5, 6], [9], {}) }
try("count") { [cnt([1, 1, 2], [], {}), cnt([1, 1, 2], [1], {}), cnt([{ k: 1 }], [], { k: 1 })] }
try("delete") { a = [1, 1, 2]; [del(a, [1], {}), a] }
try("no argument") { inc([1], [], {}) }
try("nil") { safe(nil, [1], {}) }

# the operands run once, in order, and the list is the one read then
$log = []
class Noted
  def initialize(n) = @n = n
  def to_a = ($log << :to_a; [@n, @n])
  def to_hash = ($log << :to_hash; { n: @n })
end
def recv(x) = ($log << :recv; x)
def one = ($log << :one; 1)
try("order") { recv(own).include?(one, *Noted.new(7), **Noted.new(8)) }
p $log

# a `&` operand's to_proc runs before the list and the hash are read
class Adds
  def initialize(h, l) = (@h = h; @l = l)
  def to_proc
    @h[:k] = 2
    @l << 9
    -> { :adds }
  end
end
class Quiet
  def to_proc = -> { :quiet }
end
def conv(x, a, h, b) = x.sub(*a, **h, &b)
def two(x, a, h, b) = x.delete(0, *a, **h, &b)
[{}, { j: 1 }].each do |h|
  try("adds #{h}") { g = h.dup; l = [1]; conv(own, l, g, Adds.new(g, l)) }
  try("adds lead #{h}") { g = h.dup; l = [1]; two(own, l, g, Adds.new(g, l)) }
  try("quiet #{h}") { conv(own, [1, 2], h, Quiet.new) }
end
def del1(x, a, h, b) = x.delete(*a, **h, &b)
none = ->(v) { [:none, v] }
try("proc") { [del1([1], [5], {}, none), del1([1], [1], {}, nil), conv(own, [], {}, nil)] }
try("proc hash") { [del1({ 1 => 2 }, [5], {}, none), del1({ 1 => 2 }, [1], {}, nil), del1({ 1 => 2 }, [], { k: 1 }, none)] }

# but the splat is converted ahead of it: only an Array's elements are read after
class Src
  attr_accessor :v
  def initialize(v) = @v = v
  def to_a = [@v]
end
class Same
  def initialize(l) = @l = l
  def to_a = @l
end
class Runs
  def initialize(&f) = @f = f
  def to_proc
    @f.call
    -> { :b }
  end
end
class Held
  attr_accessor :a
  def initialize = @a = [1]
  def go(x, h, b) = x.sub(*@a, **h, &b)
end
[{}, { k: 1 }].each do |h|
  s = Src.new(1)
  try("to_a #{h}") { conv(own, s, h, Runs.new { s.v = 9 }) }
  l = [1]
  s = Same.new(l)
  try("to_a's own #{h}") { conv(own, s, h, Runs.new { l << 2 }) }
  i = Held.new
  try("ivar #{h}") { [i.go(own, h, Runs.new { i.a << 2 }), i.go(own, h, Runs.new { i.a = [9] })] }
  try("no array #{h}") { [conv(own, nil, h, Runs.new {}), conv(own, { a: 1 }, h, Runs.new {}), conv(own, 5, h, Runs.new {})] }
end
