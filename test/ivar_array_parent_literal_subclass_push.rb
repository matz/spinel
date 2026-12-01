# A subclass method pushing a value of another kind onto the Array
# instance variable its parent's initialize set: the literal is built as
# the general Array
class A
  def initialize = @c = [1]
  def get = @c
end
class B < A
  def add = @c << "y"
end
b = B.new
b.add
p b.get

class S
  def initialize = @c = ["s"]
  def get = @c
end
class T < S
  def add = @c << 1
end
t = T.new
t.add
p t.get

class F < A
  def add = @c << 2.5
end
f = F.new
f.add
p f.get

class Y < A
  def add = @c.push(:s)
end
y = Y.new
y.add
p y.get

class Z < A
  def initialize
    super
    @n = 0
  end
  def add = @c << "z"
end
z = Z.new
z.add
p z.get

a = A.new
p a.get
