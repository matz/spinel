class Foo
  def take(*a) = [:foo_take, a]
  def rotate(*a) = [:foo_rot, a]
end
def f4(o, *a) = o.take(*a)
def f6(o, *a) = o.rotate(*a)
p f4(Foo.new, 1)
p f4([3, 1, 2], 1)
p f6([3, 1, 2])
p f6([3, 1, 2], 1)
p f6(Foo.new)
