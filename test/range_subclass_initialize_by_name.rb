class R < Range
end
class Foo
  def initialize(a); @a = a; end
end
def t
  yield
rescue Exception => e
  p [e.class, e.message]
end
b = [R.allocate, 1][0]
t { b.send(:initialize, 3, 4) }
p b
t { (0..1).send(:initialize, 1, 3) }
x = [(1..2), Foo.new(1)][0]
t { x.send(:initialize, 3, 4) }
