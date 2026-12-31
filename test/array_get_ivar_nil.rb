class Holder
  def initialize(v) = (@v = v)
end

def held_by_ivar_get(z)
  a = [3, 1, 2, 2]
  c = Holder.new(a).instance_variable_get(:@v)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

held_by_ivar_get(nil)
held_by_ivar_get(1)

class Cell
  def initialize(v) = (@v = v)
end

def removed_array(z)
  a = [3, 1, 2, 2]
  c = Cell.new(a).remove_instance_variable("@v")
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

removed_array(nil)
removed_array(1)
