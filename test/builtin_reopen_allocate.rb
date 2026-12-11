# allocate on a reopened Hash or Array: through the constant in any method,
# and through `self.class` in the reopening, on the builtin and on a
# subclass of the program's.

class Hash
  def blank = self.class.allocate
end

class Array
  def blank = self.class.allocate
end

class HSub < Hash; end
class ASub < Array; end

class Maker
  def hash_one = Hash.allocate
  def array_one = Array.allocate
end

m = Maker.new
h = m.hash_one
h[:a] = 1
p h, m.array_one
p({a: 1}.blank, [1].blank)
p HSub.new.blank.class, ASub.new.blank.class
