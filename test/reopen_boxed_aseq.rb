# A boxed arithmetic sequence keeps the methods
# Enumerator::ArithmeticSequence defines itself, and runs the program's
# Enumerator method for a name it inherits or a new one.
class Enumerator
  def size = 99
  def first(n = nil) = :mine
  def inspect = "mine"
  def to_s = "my to_s"
  def zz = :zz
end

def show
  p yield
rescue => e
  p e.class
end

[1.step(10, 3), (1..5) % 2, (1..9).step(3), [1, 2].each, 2].each do |x|
  next if x == 2
  show { x.size }
  show { x.first }
  show { x.first(2) }
  show { x.inspect }
  show { x.to_s }
  show { x.zz }
  show { x.send(:size) }
  show { x.send(:zz) }
  show { x.respond_to?(:zz) }
  show { x.respond_to?(:size) }
  show { x.method(:zz).call }
  show { x.method(:size).call }
end

class Enumerator
  def size = super
end

[1.step(10, 3), [1, 2].each, 2].each do |x|
  next if x == 2
  show { x.size }
end
