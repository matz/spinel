# A reopened Enumerable's method: super in it on a boxed receiver, a wrong
# number of arguments, an Enumerator it returns, and each with a rest
# parameter over an Enumerator that yields two values.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b)
    @a.each(&b)
    self
  end
end
Pair = Struct.new(:a, :b)

module Enumerable
  def count = [:s, super]
  def any? = [:s, super]
  def find_index(v) = [:s, super]
  def reduce(a) = a
  def inject(*a, &b) = [a, b ? 1 : 0, self.class]
  def each_slice(n) = [5].each
  def each_cons(n) = [5].each
  def each_entry = [5].each
  def minmax = (z = []; each { |*q| z << q }; z)
  def cycle = (z = []; each { |q| z << q }; z)
end

def try
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

p [[1, 2], 5][ARGV.size].count, [(1..3), [1]][ARGV.size].count
p [[1, 2], 5][ARGV.size].any?, [[1, 2], 5][ARGV.size].find_index(2)

try { Bag.new.reduce }
try { Bag.new.reduce(1, 2) }
try { ({a: 1}).reduce(&:+) }
try { [[1], 5][ARGV.size].reduce }
try { [1].reduce(7) }

p Bag.new(1).each_slice(2).each { |x| p x }
p [1, 2].each_cons(2).each { |x| p x }
p Pair.new(1, 2).each_entry.each { |x| p x }
p [4, 5].each_with_index.each_slice(2).each { |x| p x }

p [4, 5].each_with_index.minmax, [4, 5].each_with_index.cycle
p Pair.new(1, 2).inject, ("a".."c").inject(:+), [4].each_with_index.inject(1, &:+)
