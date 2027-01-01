# A forwarder whose `...` goes to a builtin's method beside a def of its name takes what a super, an alias or a Method
# brings it, as well as what its calls do.
class Box1
  def initialize(a) = @a = a
  def index(...) = @a.index(...)
end
class Named
  def index(name:) = "named #{name}"
end
p Named.new.index(name: 1)
class Sub1 < Box1
  def index
    super() { |x| x == 3 }
  end
end
p Box1.new([1, 2]).index(2)
p Sub1.new([1, 2, 3]).index
class Box0
  def initialize(a) = @a = a
  def index(...) = @a.index(...)
end
class Sub0 < Box0
  def index(x) = super(x)
  def find3 = Box0.instance_method(:index).bind_call(self) { |x| x == 3 }
end
p Box0.new([1, 2]).index(2)
p Sub0.new([1, 2, 3]).index(3), Sub0.new([1, 2, 3]).find3
class Box2
  def initialize(a) = @a = a
  def index(...) = @a.index(...)
end
class Box2
  alias at index
end
p Box2.new([1, 2]).index(2), Box2.new([1, 2]).at { |x| x == 2 }
class Box3
  def initialize(a) = @a = a
  def index(...) = @a.index(...)
end
b = Box3.new([1, 2])
p b.index(2), b.method(:index).call { |x| x == 2 }, b.public_send(:index) { |x| x == 1 }
class Box4
  def initialize(a) = @a = a
  def sum(...) = @a.pick(...)
end
class Src
  def pick(x = 0, k: 5) = [x, k]
  def rindex(a) = a
end
class Sub4 < Box4
  def sum(x) = super(x, k: 2)
end
p Box4.new(Src.new).sum(1), Sub4.new(Src.new).sum(3)
