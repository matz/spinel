class Holder
  @@kept = [0]
  def self.keep(x) = (@@kept = x)
  def self.kept = @@kept
end

def held_by_class_variable(z)
  a = [3, 1, 2, 2]
  Holder.keep(a)
  c = Holder.kept
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

held_by_class_variable(nil)
held_by_class_variable(1)

class FloatHolder
  @@floats = [0.0]
  def self.store(x) = (@@floats = x)
  def self.items = @@floats
end

def read_floats(z)
  a = [3.0, 1.0, 2.0, 2.0]
  FloatHolder.store(a)
  c = FloatHolder.items
  a[a.size + 2] = 9.0 if z
  i = 0
  while i < c.size
    v = c[i]
    p v
    i += 1
  end
end

read_floats(nil)
read_floats(1)
