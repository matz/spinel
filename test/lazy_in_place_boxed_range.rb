# A lazy chain over a Range whose start is a block's parameter, forced where it is
# written, in a program that also holds a Lazy as a value (a flat_map stage makes one).
p [1, 2].lazy.flat_map { |x| (x..).lazy.map { |y| y * 2 }.first(2) }.first(3)
p [1, 2].lazy.flat_map { |x| [x].lazy }.first(2)
p [1, 2].lazy.flat_map { |x| (x..).lazy.select(&:odd?).first(2).lazy }.first(3)
p [1, 2].lazy.flat_map { |x| [(x..).lazy.map { |y| y }.first(1), x] }.to_a

def held(a) = a.lazy.map { |x| x * 2 }
p held([1, 2]).to_a

def up(x) = (x..).lazy.map { |y| y * 2 }.first(2)
p up(3), up(5)
p [1, 2].lazy.map { |x| (x..).lazy.select(&:even?).first }.to_a
p [1, 2].map { |x| (x..x + 2).lazy.reject(&:odd?).to_a }
p [1, "a"].map { |x| (x..).lazy.map { |y| y }.first(2) }
p [1, 2].lazy.filter_map { |x| (x..).lazy.map { |y| y }.first(x) if x > 1 }.to_a

# a held chain over such a Range is still a Lazy
x = [3, nil][0]
r = (x..).lazy
p r.map { |v| v + 1 }.first(2)
