# A bare allocate (and self.allocate) in a class method of a reopened Hash
# or Array, in a program with no subclass of Hash or Array: an empty
# instance of the builtin.

class Hash
  def self.fresh = allocate
  def self.fresh_self = self.allocate
end

class Array
  def self.fresh = allocate
  def self.fresh_self = self.allocate
end

p Hash.fresh, Hash.fresh_self.class
h = Hash.fresh
h[:a] = 1
p h, h.size
p Array.fresh, Array.fresh_self.class
