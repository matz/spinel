# Kernel's select takes 1..4 arguments; a class of the program's named Kernel and an Array's own select have their counts
module M
  class Kernel
    def self.select = :nested
  end
  def self.direct(*args) = Kernel.select(*args)
  def self.computed(name, *args) = Kernel.__send__(name, *args)
end
p M.direct
p M.computed(:select)

class Items < Array
  def bare(*a) = select(*a)
  def with_block(*a, &b) = select(*a, &b)
end
e = Items.new([1, 2]).bare
p e.class
p e.to_a
p Items.new([1, 2]).with_block { |x| x > 1 }.to_a

class Table < Hash
  def bare(*a) = select(*a)
  def with_block(*a, &b) = select(*a, &b)
end
t = Table.new
t[:a] = 1
p t.bare.class
p t.with_block { |k, v| v > 1 }.to_a
p t.with_block { |k, v| v == 1 }.to_a
