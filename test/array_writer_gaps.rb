class Holder
  attr_accessor :v
  def initialize(v) = (@v = v)
end

def by_writer(z)
  a = [3, 1, 2, 2]
  h = Holder.new([0])
  h.v = a
  c = h.v
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

class Cell
  attr_accessor :v
  def initialize(v) = (@v = v)
end

def by_ivar_set(z)
  a = [3, 1, 2, 2]
  h = Cell.new([0])
  h.instance_variable_set(:@v, a)
  c = h.v
  a[a.size + 2] = 9 if z
  i = 0
  while i < c.size
    v = c[i]
    p v
    i += 1
  end
end

by_writer(1)
by_ivar_set(1)
