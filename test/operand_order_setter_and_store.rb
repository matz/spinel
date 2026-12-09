# Operand evaluation order and single-evaluation for attribute writers,
# container stores, identity checks, and buffered String/IO calls.
require "stringio"

$log = []
def mark(n, v)
  $log << n
  v
end

# Concrete attr_writer on a nullable scalar ivar (nil-bit carrier):
# receiver must be evaluated once and before the right-hand side.
class Box
  attr_accessor :x, :label
  def initialize
    @x = nil
    @label = "a"
  end
end

b = Box.new
$log.clear
mark(1, b).x = mark(2, 42)
p [$log, b.x]

# Nested prelude in attr_writer right-hand side must run after receiver.
$log.clear
mark(1, b).label = mark(2, "v=#{mark(3, b.label)[0]}")
p [$log, b.label]

# Boxed attr_writer: right-hand side prelude must not hoist ahead of receiver.
class Other
  attr_accessor :x
end

def box_pick(flag, a, c)
  flag ? a : c
end

def side_val(obj)
  $log << :rhs
  obj.is_a?(Box) ? 99 : 0
end

$log.clear
res = box_pick(true, b, Other.new)
mark(1, res).x = mark(2, side_val(res))
p [$log, b.x]

# Hash#[]= on a general Hash with a nested key prelude and typed FloatArray#[]=.
class Var
  attr_reader :name
  def initialize(name) = @name = name
end

class Call
  attr_reader :name
  def initialize(name) = @name = name
end

env = { "a" => 1, 2 => 3 }
nodes = [Var.new(+"x"), Call.new("f")]
$log.clear
mark(1, env)[mark(2, mark(3, nodes)[mark(4, 1)].name)] = mark(5, 9)
p [$log, env["f"]]

probs = [0.0, 0.0]
vals = [1.5, 2.5]
$log.clear
mark(1, probs)[mark(2, 1)] = mark(3, mark(4, vals)[mark(5, 1)])
p [$log, probs]

# hold_operand and String#append_as_bytes must keep nested preludes in place.
kept = [1, nodes[0].name]
$log.clear
eq_res = mark(1, kept[1]).equal?(mark(2, mark(3, nodes)[mark(4, 0)].name))
p [$log, eq_res]

buf = +""
$log.clear
mark(1, buf).append_as_bytes(mark(2, "a"), mark(3, 65), mark(4, mark(5, "y") * mark(6, 2)), mark(7, 66))
p [$log, buf]

# IO#puts with a nested argument prelude.
out = StringIO.new
$log.clear
mark(1, out).puts(mark(2, mark(3, "hello").sub(/l+/, mark(4, "L"))))
p [$log, out.string]
