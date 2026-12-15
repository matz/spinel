# A send of a name the run decides, on an Array, handing on a block
# (a nil or Proc local, or a literal one): every arm builds, and the
# arms that take the block answer as the method does.
def pick(names, i) = names[i]

b = nil
a = [1]
a.__send__(pick([:push, :x], 0), 2, &b)
p a

nums = [3, 1, 2]
desc = proc { |x, y| y <=> x }
p nums.__send__(pick([:max, :x], 0), 2, &b)
p nums.__send__(pick([:max, :x], 0), 2, &desc)
p nums.__send__(pick([:min, :x], 0), 2, &desc)
p(nums.__send__(pick([:max, :x], 0), 2) { |x, y| y <=> x })
begin
  nums.__send__(pick([:bsearch, :x], 0), 2, &b)
rescue ArgumentError => e
  p e.message
end

c = [3, 1, 2]
p c.__send__(pick([:delete, :x], 0), 9, &b)
p c.__send__(pick([:delete, :x], 0), 1, &b)
p c.delete(9, &b)
p c

s = ["x", "z"]
p s.delete("y", &b)
p s.delete("x", &b)
p s
f = [1.5]
p f.delete(2.5, &b)
p f.delete(1.5, &b)
