class Foo
  def take(*a) = [:foo_take, a]
end
def go(o, nm, *a) = o.public_send(nm, *a)
p go(Foo.new, :take, 1)
p go([3, 1, 2], :take, 1)
