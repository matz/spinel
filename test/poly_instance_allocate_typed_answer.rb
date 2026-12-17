# An instance method named allocate that answers a typed value, called on a
# receiver of more than one class beside a class's own self.allocate.
class Pool
  def allocate = :pool
end
class Slab
  def self.allocate = :slab
end
o = Pool.new
o = 1 if ARGV.size > 99
p o.allocate
class Q
  def allocate = [:pooled, 5]
end
q = Q.new
q = "x" if ARGV.size > 99
p q.allocate
class R
  def allocate = [5]
end
def take(o) = o.allocate
p take(R.new)
take(-1) if ARGV.size > 99
p((o.allocate rescue :err))
