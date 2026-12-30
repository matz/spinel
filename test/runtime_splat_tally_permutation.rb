# tally, permutation, chunk_while and slice_when given a splat whose length only the run time knows.
def try
  yield
rescue ArgumentError, TypeError => e
  e.class
end
none = ARGV.dup
one = ARGV.empty? ? [1] : []
two = ARGV.empty? ? [1, 2] : []
seen = ARGV.empty? ? [{ 1 => 5 }] : []

[[1, 2, 2], (1..2), [1, 2, 2].each].each do |e|
  p try { e.tally(*none) }
  p try { e.tally(*seen) }
  p try { e.tally(*two) }
end
a = [1, 2, 2]
p a.tally(*none), a.tally(*seen)
p (1..2).tally(*none), a.each.tally(*seen)
p a.tally(*none) { |x| raise "not called" }

p [1, 2].permutation(*none).to_a, [1, 2].permutation(*one).to_a
[none, one].each { |c| [1, 2].permutation(*c) { |x| p x } }
p try { [1, 2].permutation(*two) { |x| p x } }

[a, (1..3), a.each].each do |e|
  [none, one].each do |c|
    p try { e.chunk_while(*c) { |x, y| x == y }.to_a }
    p try { e.slice_when(*c) { |x, y| x != y }.to_a }
  end
end
p try { a.chunk_while(*none) { |x, y| x == y }.to_a }
p try { a.slice_when(*one) { |x, y| x == y }.to_a }

[none, one, two, one.map { |i| i..2 }, two + two].each { |c| p try { [1, 2, 3].fill(*c) { |i| i * 10 } } }
p try { [1, 2, 3].fill(1, *one) { |i| i * 10 } }
p try { [1, 2, 3].fill(0, *none) }
s = %w[a b c]
s.fill(*one) { |i| i.to_s }
p s

def tally(e, *a, &b) = e.tally(*a, &b)
p tally([1, 2, 2]), tally([1, 2, 2]) { raise "not called" }, tally(1..2, { 1 => 5 })

# tally uses no block, one of the method's own included, and its Method takes a splat too
def tally(e, *a, &b) = e.tally(*a, &b)
p tally([1, 2, 2]), tally([1, 2, 2]) { raise "not called" }, tally(1..2, { 1 => 5 })
p [1, 2, 2].tally(*none) { raise "not called" }
p [1, 2, 2].method(:tally).call(*none)
def filled(a, *n, &b) = a.fill(*n, &b)
p filled([1, 2, 3], 1) { |i| i * 10 }, filled([1, 2, 3], 7)

# each_entry answers its receiver
[1..2, { 1 => 2 }, [1, 2]].each do |v|
  p v.each_entry(*none) { |x| p x }
  p try { v.each_entry(*one) { |x| p x } }
end
p((1..2).each_entry(*none) { |x| p x })
p({ 1 => 2 }.each_entry(*none) { |x| p x })
p try { [1, 2].each_entry(*one) { |x| p x } }

# only an Enumerable's tally is split: any other receiver gets the call as written
class Nums
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
end
class Missing
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
[Nums.new(1, 1), Missing.new, 5, nil].each do |e|
  [none, seen, two].each do |c|
    p try { e.tally(*c) }
  rescue NoMethodError => x
    p x.class
  end
end
