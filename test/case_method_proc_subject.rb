# A Method converted to a Proc still calls the same body for ===.
def check(x)
  p x
  true
end
fn = method(:check).to_proc
case 1.5
when fn then p :float
end

def trailing(a = 0, *middle, last)
  p [a, middle, last]
  true
end
p(case "hi"
  when method(:trailing).to_proc then :post
  end)

def range_arg(x)
  p x
  true
end
case 1..3
when method(:range_arg).to_proc then p :range
end

def maybe(n) = n > 0 ? nil : 3
def see(x)
  p x
  true
end
see(2)
m = method(:see)
case maybe(1)
when m then p :nullable
end
case maybe(1)
when m.to_proc then p :converted
end

# A builtin wrapper carries its receiver in the preceding slot.
includes_nil = [nil, 3].method(:include?)
p(case maybe(1) when includes_nil then true else false end)
p(case maybe(1) when includes_nil.to_proc then true else false end)

# Building the matcher can run another Proc. Its receiver survives GC
# while the predicate runs.
class Predicate
  def initialize(n)
    @n = n
  end

  def check(value)
    GC.start
    p [@n, value]
    true
  end
end
maker = ->(n) { Predicate.new(n) }
case 1.75
when maker.call(7).method(:check).to_proc then p :nested
end
