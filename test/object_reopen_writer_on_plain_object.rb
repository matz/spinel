# A writer the program's Object reopening defines, called on a plain
# Object.new, a value of another class beside it, and through send.
class Object
  attr_writer :aw
  attr_accessor :ac
  def m3=(x)
    @m3 = x
  end
  attr_reader :m3
  def m2(x) = x + 1
end

o = Object.new
o.aw = 3
p o.instance_variable_get(:@aw)
v = (o.aw = 4)
p v
p o.send(:aw=, 5)
p o.instance_variable_get(:@aw)
o.ac = 6
p o.ac
o.m3 = 7
p o.m3
p o.m2(1)

class Foo
  attr_writer :aw
  def aw = @aw
end
fs = [Foo.new, Object.new]
fs.each { |q| q.aw = 8 }
p fs[0].aw
p fs[1].instance_variable_get(:@aw)
p [Object.new, "s".dup, [1]].map { |e| e.ac = 9 }
