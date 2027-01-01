# instance_exec with no block runs its arguments, and what they raise comes first.
def t; yield; rescue Exception => e; puts e.class; end
z = ARGV.size
def zero = 0
t { nil.instance_exec(1 / z) }
t { "s".instance_exec(Integer("q")) }
t { 3.instance_exec(NOPE) }
t { [1, "a"].first.instance_exec(1 / z) }
t { Object.new.instance_exec(1 / z) }
t { String.instance_exec(1 / z) }
t { true.instance_exec(a: 1 / z) }
t { true.instance_exec(*[1 / z]) }
t { true.instance_exec(1, :a, "s", nil, 1.5, [1], {a: 1}, 1..2) }
t { true.instance_exec(-> { 1 }, zero, @x, self) }
t { true.instance_exec([1 / z]) }
t { true.instance_exec("#{1 / z}") }
t { (z == 0).instance_exec(1 / z) }
t { true.instance_eval }
t { true.instance_exec }
t { true.instance_exec(puts("a"), 1 / z, puts("b")) }

# A `**` operand is converted before the missing block is seen.
class ToHash
  def to_hash = (puts "to_hash"; { a: 1 })
end
h = ToHash.new
one = z + 1
t { true.instance_exec(**h) }
t { true.instance_exec(**one) }
t { true.instance_exec(**{}) }
t { true.instance_exec(**nil) }
t { true.instance_exec(k: puts("k"), **h, z: puts("z")) }
