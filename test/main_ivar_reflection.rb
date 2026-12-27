# main's instance variables by reflection: the list in the order they were assigned, a set, a get, a defined? and a
# removal, with self written or not, in a block, in a def of the top level and by a name read at run time
@n = 3
@s = "a"
@f = 1.5
@a = [1]
@b = true
@y = :q
@r = (1..3)
@h = { a: 1 }
@z = nil
p instance_variables
%w[a].each { p remove_instance_variable(:@n), remove_instance_variable(:@s), remove_instance_variable(:@f) }
p self.remove_instance_variable(:@a), remove_instance_variable("@b"), remove_instance_variable(:@y), remove_instance_variable(:@r), remove_instance_variable(:@h)
p instance_variables, @n, @s, @f, @a, @b, @y, @r, @h
@s = +"b"
@n = 1
p instance_variables
@n += 1
@s << "c"
@a ||= []
@q, @w = 1, 2
p instance_variables, @n, @s, @a

@n2 = 1
@s2 = "a"
k = ARGV.size > 5 ? :@n2 : :@s2
p remove_instance_variable(k), instance_variables
p instance_variable_defined?(k), instance_variable_get(k)
instance_variable_set(k, "z")
p instance_variables, @s2, instance_variable_defined?(k)
instance_variable_set("@q#{ARGV.size}", 3)
p instance_variables
