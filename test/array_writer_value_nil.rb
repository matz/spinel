class Holder
  attr_accessor :v
  def initialize(v) = (@v = v)
end

def by_writer
  a = [3, 1, 2, 2]
  h = Holder.new([0])
  c = (h.v = a)
  c[c.size + 2] = 9
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def by_ivar_set
  a = [3, 1, 2, 2]
  h = Holder.new([0])
  c = h.instance_variable_set(:@v, a)
  c[c.size + 2] = 9
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

by_writer
by_ivar_set
