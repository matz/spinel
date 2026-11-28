# instance_variable_set on a boxed receiver that is main stores into the
# slot main's own @x reads: the value it stores may be of another type than
# the ones main writes itself, and the slot holds it as it is.
@x = 1
@y = "a"
@z = [1]
@n = 2
o = [self, Object.new].first
o.instance_variable_set(:@x, "str")
p @x
p o.instance_variable_get(:@x)
[self, Object.new].each { |r| r.instance_variable_set(:@y, :sym) }
p @y
[self, Object.new].each { |r| r.instance_variable_set(:@z, nil) }
p @z
# a value of the slot's own type leaves it as it was
o.instance_variable_set(:@n, 3)
p @n + 1
# a computed name reaches every slot main declares
nm = [:@x, :@q].first
[self, Object.new].each { |r| r.instance_variable_set(nm, 4.5) }
p @x
# two stores in one statement, and one answer used as a value
p [o.instance_variable_set(:@y, 1), o.instance_variable_set(:@z, [2])], @y, @z
# the explicit self form
self.instance_variable_set(:@x, :t)
p @x
def store(r, v) = r.instance_variable_set(:@n, v)
store([self, 1].first, "deep")
p @n
store(Object.new, 0)
p @n
