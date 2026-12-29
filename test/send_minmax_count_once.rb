# max(n) { } or min(n) { } sent by a run-time name, beside a class of the
# program with a method of the name: the count's expression runs once.
class Bag
  def max(n = 1) = [:max, n, block_given?]
  def min(n = 1) = [:min, n, block_given?]
end

k = 0
[[3, 1, 2], 1..3, Bag.new].each do |r|
  %i[max min].each do |name|
    p [r.send(name, k += 1) { |a, b| b <=> a }, k]
  end
end

def count(list) = (list << list.size + 1).size
list = []
[[3, 1, 2], { a: 1, b: 2, c: 3 }].each do |r|
  %i[min max].each { |name| p r.public_send(name, count(list) % 3) { |a, b| a <=> b }, list }
end

# one that raises in its count, and one the receiver does not answer
[[3, 1, 2], 5].each do |r|
  p r.send(%i[max min][ARGV.size], (k += 1) - 20) { |a, b| a <=> b }
rescue ArgumentError, NoMethodError => e
  p e.class, k
end

# a list the class's own method widens
class Pile
  def max(x) = x << 1.5
  def min(x) = x
end
[[[3, 1, 2], Pile.new][ARGV.size + 1]].each do |r|
  p r.send(%i[max min][ARGV.size], ARGV.empty? ? [] : [1]) { |a, b| a <=> b }
  p r.send(%i[max min][ARGV.size], ARGV.empty? ? [1] : [2.5]) { |a, b| a <=> b }
end
