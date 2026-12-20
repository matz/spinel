# A local that holds an object, an Integer or a String on one path takes an
# empty Array or Hash from `||=` on the other, as it does from a plain write.
class Bag
  def initialize = @n = 0
  def <<(v)
    @n += 1
    self
  end
  def []=(k, v)
    @n += 10
  end
  def n = @n
end
def arr(c)
  a = Bag.new if c
  a ||= []
  a << 1
  a
end
def hsh(c)
  h = Bag.new if c
  h ||= {}
  h[:k] = 1
  h
end
def int(c)
  a = 5 if c
  a ||= []
  a
end
def str(c)
  a = "s" if c
  a ||= []
  a
end
def new_arr(c)
  a = Bag.new if c
  a ||= Array.new
  a << 2
  a
end
def new_hash(c)
  a = Bag.new if c
  a ||= Hash.new
  a[:z] = 3
  a
end
def andw(c)
  a = Bag.new
  a &&= [] if c
  a.class
end
def same(c)
  a = [1] if c
  a ||= []
  a << 9
  a.sum
end
p arr(false), arr(true).n, hsh(false), hsh(true).n, int(false), int(true), str(false), str(true)
p new_arr(false), new_arr(true).n, new_hash(false), new_hash(true).n, andw(false), andw(true), same(false), same(true)
