class Parent
  def pass(x) = x
  def explicit(x) = x
end

class Child < Parent
  def pass(x) = super
  def explicit(x) = super(x)
end

def by_super
  a = [3, 1, 2, 2]
  c = Child.new.pass(a)
  c[c.size + 2] = 9
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def by_explicit
  a = [3, 1, 2, 2]
  c = Child.new.explicit(a)
  c[c.size + 2] = 9
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

by_super
by_explicit
