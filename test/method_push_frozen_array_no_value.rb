# Array#push with no value on a frozen Array raises FrozenError, also when
# it is called through its Method: directly, through a held value, and with
# an empty splat. An unfrozen Array answers itself. The arguments are all
# evaluated before push refuses, as CRuby evaluates them.
def try
  p yield
rescue FrozenError => e
  p e.class
end
ints = [1, 2].freeze
ip = ints.method(:push)
try { ip.call }
try { [ip][0].call }
try { ip.call(*[]) }
strs = ["x"].freeze
sp = strs.method(:push)
try { sp.call }
try { [sp][0].call }
@a = []
def add(x) = @a << x
ap = @a.method(:push)
add(1)
@a.freeze
try { ap.call }
try { [ap][0].call }
open = [3]
op = open.method(:push)
p op.call, [op][0].call, op.call(*[]), op.call(4, 5)
n = m = nil
try { ip.call((n = 1), (m = 2)) }
p [n, m]
k = nil
try { sp.call((k = "a" * 3), "b") }
p k
grow = ["q"]
gp = grow.method(:push)
p gp.call("a" + "b", "c" * 40, "d".upcase)
def maybe(f) = f ? "w" : nil
held = ["h"]
hp = held.method(:push)
none = maybe(false)
hp.call(none, "i")
hp.call(*[none, "j"])
p held, held.compact.size
