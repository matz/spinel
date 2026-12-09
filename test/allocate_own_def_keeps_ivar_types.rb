# A program's own `def allocate` (an instance method, and a class method)
# is no Class#allocate: the ivars initialize sets stay non-nil.
class Pool
  attr_reader :n, :f
  def initialize = (@n = 5; @f = true)
  def allocate = [:pooled, @n]
end

class Slab
  attr_reader :size
  def initialize = @size = 64
  def self.allocate = :slab
end

def take(o) = o.allocate

pool = Pool.new
p pool.allocate
p take(pool)
p Slab.allocate
p pool.n + 1, pool.f
p Slab.new.size * 2
