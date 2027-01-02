# A builtin given a block and a splat whose length only the run time knows takes the count the splat holds.
def try
  yield
rescue ArgumentError, TypeError => e
  e.class
end
none = ARGV.dup
one = ARGV.empty? ? [2] : []
two = ARGV.empty? ? [2, 3] : []

[none, one, two].each do |a|
  p try { [3, 1, 2].sum(*a) { |x| x * 2 } }
  p try { (1..3).sum(*a) { |x| x * 2 } }
  p try { [3, 1, 2].each.sum(*a) { |x| x * 2 } }
  p try { { 1 => 2 }.sum(*a) { |k, v| k + v } }
  # a pattern leaves the block unused
  p try { [3, 1, 2].any?(*a) { |x| x > 2 } }
  p try { (1..3).all?(*a) { |x| x > 0 } }
  p try { [3, 1, 2].each.none?(*a) { |x| x > 5 } }
  p try { [3, 1, 2].one?(*a) { |x| x > 2 } }
  # these take no argument
  p try { [3, 1, 2].sort(*a) { |x, y| y <=> x } }
  p try { (1..3).sort(*a) { |x, y| y <=> x } }
  p try { [3, 1, 2].minmax(*a) { |x, y| y <=> x } }
  p try { (1..3).minmax(*a) }
  p try { [3, 1, 2].to_h(*a) { |x| [x, x * 2] } }
  p try { { 1 => 2 }.to_h(*a) { |k, v| [v, k] } }
end

# the block's own variables, next, break and the order of evaluation
total = 0
p [1, 2, 3].any?(*none) { |x| total += x; false }
p total
p [1, 2, 3].sum(*none) { |x| next 0 if x == 2; x }
p [1, 2, 3].sum(*none) { |x| break :left if x == 2; x }
log = []
(log << :recv; [1, 2]).sort(*(log << :args; none)) { |x, y| log << :block; y <=> x }
p log

# a splat inside the block of another
p [[1, 2], [3]].sum(*none) { |r| r.sum(*none) { |x| x * 2 } }
p [[1, 2], [3]].any?(*none) { |r| r.any?(*none) { |x| x == 3 } }
p [1, 2].fetch(*(one.map { 9 })) { |i| [4, 5].fetch(*(one.map { 8 })) { |j| [i, j] } }

# too many arguments are the builtin ArgumentError's, in a module with one of its own too
module Shadowed
  class ArgumentError < StandardError; end
  def self.sorted(*a) = [3, 1].sort(*a)
  def self.minmaxed(*a) = [3, 1].minmax(*a)
  def self.hashed(*a) = [[3, 1]].to_h(*a)
  def self.walked(*a) = [3, 1].each(*a) { |x| x }
  def self.folded(*a) = [3, 1].inject(*a) { |x, y| x + y }
end
def raised
  yield
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
raised { Shadowed.sorted(1) }
raised { Shadowed.minmaxed(1, 2) }
raised { Shadowed.hashed(1) }
raised { Shadowed.walked(1) }
raised { Shadowed.folded(1, 2, 3) }

# a value without the method raises NoMethodError, whatever the count
def ordered(o, *a) = o.sort(*a) { |x, y| y <=> x }
def paired(o, *a) = o.to_h(*a) { |x| [x, 1] }
def mapped(o, *a) = o.map(*a) { |x| x }
[[3, 1, 2], 5, nil].each do |o|
  [[], [1]].each do |a|
    %i[ordered paired mapped].each do |m|
      p(m == :ordered ? ordered(o, *a) : m == :paired ? paired(o, *a) : mapped(o, *a))
    rescue NoMethodError, ArgumentError => e
      puts "#{e.class}: #{e.message}"
    end
  end
end
