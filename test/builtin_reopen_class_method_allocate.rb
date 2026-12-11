# A bare allocate (and self.allocate) in a class method of a reopened Hash
# or Array: an empty instance of the receiving class, the builtin or a
# subclass of the program's that no other call builds.

class Hash
  def self.fresh = allocate
  def self.fresh_self = self.allocate
end

class Array
  def self.fresh = allocate
end

class HSub < Hash; end
class ASub < Array; end

p Hash.fresh, Hash.fresh.class
p HSub.fresh.class, HSub.fresh_self.class
h = HSub.fresh
h[:a] = 1
p h, h.size
p Array.fresh, ASub.fresh.class
