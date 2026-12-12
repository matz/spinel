# An instance_variable_set of a computed name marks the ivar it names, so
# the order of a family with a conditional write is kept.
class A
  def initialize(f)
    @a = 1
    @b = 2 if f
    @c = 3
    @b = 4 unless f
  end
  def put(n, v) = instance_variable_set("@#{n}", v)
  def put2(n, v) = send(:instance_variable_set, "@#{n}", v)
end
x = A.new(false)
p x.instance_variables
x.put("d", 5)
p x.instance_variables
x.put("b", 7); x.put2("e", 6); x.put2("a", 0)
p x.instance_variables
y = A.new(true)
[1, 2].each { |i| y.put("n#{i}", i) }
y.put("c", 9)
p y.instance_variables

class B
  def initialize(f)
    @a = 1
    @b = 2 if f
  end
  def put(n, v) = instance_variable_set(n, v)
end
b = B.new(false)
b.put(:@z, 1)
b.put(:@y, 2)
p b.instance_variables
