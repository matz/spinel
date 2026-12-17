# Enumerator::Lazy over an integer range or array: the whole chain of
# map/select/reject/filter/take_while fuses into one loop that pulls only as
# many elements as the terminal (first(n) / take(n) / to_a / force) needs, so an
# endless range works.

p (1..Float::INFINITY).lazy.map { |x| x * 2 }.first(5)
p (1..Float::INFINITY).lazy.select { |x| x.even? }.first(3)
p (1..).lazy.select { |x| x % 3 == 0 }.first(4)

# chained transforms
p (1..10).lazy.map { |x| x * x }.select { |x| x > 10 }.first(2)
p (1..100).lazy.select { |x| x.even? }.map { |x| x * 10 }.first(3)
p (1..20).lazy.reject { |x| x.even? }.first(5)

# array source + to_a / take
p [1, 2, 3, 4].lazy.map { |x| x + 1 }.to_a
p [10, 20, 30, 40, 50].lazy.select { |x| x > 25 }.to_a
p (1..10).lazy.take_while { |x| x < 5 }.to_a

# first with no count still returns a single element (existing path)
p (1..Float::INFINITY).lazy.select { |x| x > 100 }.first

# a `next v` in a stage's block is that block's value for the item (a bare
# `next` is nil), and the item goes on through the later stages
xs = [5, 3, 8, 1]
p xs.lazy.map { |x| next 0 if x > 5; x }.to_a
p xs.lazy.select { |x| next true if x > 5; false }.to_a
p xs.lazy.reject { |x| next if x > 5; true }.to_a
p xs.lazy.filter_map { |x| next x * 10 if x > 4; nil }.to_a
p xs.lazy.take_while { |x| next true if x < 8; false }.to_a
p xs.lazy.drop_while { |x| next false if x == 3; true }.to_a
p xs.lazy.flat_map { |x| next [x, x] if x > 4; [] }.to_a
p (1..).lazy.map { |x| next x * 100 if x.even?; x }.select { |x| next false if x == 3; true }.first(3)
p xs.each.lazy.map { |x| begin; next -x if x > 4; x; ensure; print "."; end }.to_a

# a stage's block runs after the call that took it returned, so its `break`
# is a LocalJumpError, also in a method and in a chain inside another stage
def lazy_break(xs)
  xs.lazy.map { |x| break 9 if x == 8; next 0 if x == 3; x }.to_a
rescue LocalJumpError => e
  e.message
end
p lazy_break(xs)
p xs.lazy.map { |x| next 0 if x == 3; x }.each { |x| break x * 10 if x == 0 }
p((xs.lazy.map { |x| next 0 if x == 3; [1].lazy.select { |y| break if x == 8; y }.to_a }.to_a rescue $!.class))
