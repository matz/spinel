# A break in the block of a value walk's with_index leaves the whole call with
# the break's value, and a block that takes one parameter gets the element.
class Bag
  include Enumerable
  def each
    yield 3
    yield 1
    yield 2
  end
end

def offset(n) = n > 5 ? 1 : 2
def first_big(a) = a.sort_by.with_index { |x, i| return [x, i] if x > 2; x }

a = [3, 1, 2]
h = { a: 2, b: 1 }

# sort_by
p a.sort_by.with_index { |x, i| break "s" if i > 1; x }
p a.sort_by.with_index { |x, i| break if i > 1; x }
p a.sort_by.with_index { |x, i| break [x, i] if i > 1; x }
p a.sort_by.with_index(offset(6)) { |x, i| break i if x == 1; x }
p a.sort_by.with_index { |x, i| break "never" if i > 5; x }
p a.sort_by.with_index(nil) { |x, i| i.even? ? x : 9 }
p a.sort_by.each_with_index { |x, i| break :each if i > 1; x }
p a.sort_by.each_with_index { |x, i| i > 1 ? 0 : x }
p (1..9).each.sort_by.with_index { |x, i| break [x, i] if i > 3; x }
p h.sort_by.with_index { |(k, v), i| break [k, v, i] if i > 0; v }
p Bag.new.sort_by.with_index { |x, i| break [x, i] if i > 1; x }
p [].sort_by.with_index { |x, i| break "none"; x }
p first_big([1, 3])

# one parameter, or none
p a.sort_by.with_index { |x| -x }
p a.sort_by.with_index { -_1 }
p a.sort_by.with_index(1) { |x| break x if x == 1; x }
p a.sort_by.with_index { break "no parameter" }
p h.sort_by.with_index { |x| x[1] }
p h.sort_by.with_index { |(k, v)| v }
p Bag.new.sort_by.with_index { |x| -x }

# the other walks
p a.min_by.with_index { |x, i| break "min" if i > 1; x }
p a.max_by.with_index { |x, i| break [x, i] if i > 1; x }
p a.minmax_by.with_index { |x, i| break x if i > 1; x }
p a.group_by.with_index(2) { |x, i| break [x, i] if x == 2; x }
p a.partition.with_index { |x, i| break "partition" if i > 1; x > 1 }
p a.flat_map.with_index { |x, i| break "flat_map" if i > 1; [x] }
p a.find_index.with_index { |x, i| break "find_index" if i == 1; false }
p a.min_by.with_index { |x, i| break "never" if i > 5; -i }

# inside another loop, only the walk is left
p [3, 1].map { |o| a.sort_by.with_index { |x, i| break o + i if i > 0; x } }
