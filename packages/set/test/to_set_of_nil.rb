# nil has no to_set, however the program comes by it, and `x&.to_set` is nil
# for a nil x.
def list(n) = n > 0 ? [1, 2, 2] : nil
def table(n) = n > 0 ? { a: 1 } : nil
class Pair
  include Enumerable
  def each = (yield 1; yield 2; self)
end
def pair(n) = n > 0 ? Pair.new : nil
class Holder
  attr_accessor :items
end

def try
  p yield
rescue NoMethodError => e
  puts "#{e.message} #{e.name.inspect} #{e.receiver.inspect}"
end

try { nil.to_set }
try { nil.to_set { |x| x } }
none = nil
try { none.to_set }
try { list(0).to_set }
try { table(0).to_set }
try { pair(0).to_set }
holder = Holder.new
try { holder.items.to_set }
try { 5.to_set }
try { "ab".to_set }
try { :ab.to_set }
try { 1.5.to_set }
try { true.to_set }

try { nil&.to_set }
try { list(0)&.to_set }
try { list(1)&.to_set }
try { list(1)&.to_set { |x| x * 10 } }
try { list(0)&.to_set&.size }
try { table(0)&.to_set }
try { table(1)&.to_set }
try { pair(0)&.to_set }
try { pair(1)&.to_set }
try { holder.items&.to_set }
holder.items = [3, 3]
try { holder.items&.to_set }
try { holder.items.to_set }
try { (1..3)&.to_set }
Point = Struct.new(:x, :y)
try { Point.new(1, 2).to_set }
try { [Point.new(1, 2), nil].map { |q| q&.to_set } }
try { nil.to_a.to_set }
