# Array#push with no value on a frozen Array raises FrozenError, also when
# it is called through its Method: directly, through a held value, and with
# an empty splat. An unfrozen Array answers itself.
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
