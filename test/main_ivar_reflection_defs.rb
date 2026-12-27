# The same reflection in a def of the top level, on main and on an object of a class, and where nothing is assigned yet
def f = @n = 1
def g
  instance_variable_set(:@m, "s")
  p instance_variables
  remove_instance_variable(:@n)
end
f
p g, @m, instance_variables
@n = nil
p instance_variables

class K
  def initialize = @own = 1
  def go = tag8(5)
end
def tag8(v)
  instance_variable_set(:@tag, v)
  p instance_variables, instance_variable_get(:@tag)
  remove_instance_variable(:@tag)
end
p K.new.go
p tag8(6), instance_variables
o = Object.new
o.instance_variable_set(:@w, 1)
p o.instance_variables, o.remove_instance_variable(:@w), o.instance_variables
[self, o, K.new].each { |x| p x.instance_variables }
K.new.instance_eval { p instance_variables; instance_variable_set(:@v, 2); p @v }
begin
  remove_instance_variable(:@nope)
rescue NameError => e
  p e.message, e.name, e.receiver.equal?(self)
end

@n5 = 3
p self.remove_instance_variable(:@n5)
p @n5, instance_variables
begin
  remove_instance_variable(:@n5)
rescue NameError => e
  p e.class, e.message, e.name
end

@b9 = 1
@a9 = 2 if ARGV.size > 5
p instance_variables
@a9 = 2
p instance_variables
[1].each { instance_variable_set(:@c9, _1) }
p instance_variables, @c9
