# A send whose name is made at run time finds Object's instance_variables,
# instance_variable_get, instance_variable_set and
# instance_variable_defined? on an object of a program class.
class P
  def initialize = (@a = 1)
  def one(a) = a
end
def snd4(o, m) = o.__send__(m, 1, 2, 3, 4)
def snd1(o, m, a) = o.__send__(m, a)
def snd2(o, m, a, b) = o.public_send(m, a, b)
def s0(o, m) = o.__send__(m)
x = P.new
p((snd4(x, ("instance_variable_" + "set").to_sym) rescue [$!.class, $!.message]))
p s0(x, "instance_" + "variables")
p snd1(x, "instance_variable_" + "get", :@a)
p snd2(x, "instance_variable_" + "set", :@a, 7)
p snd1(x, "instance_variable_" + "get", "@a")
p snd1(x, "instance_variable_" + "defined?", :@a)
p snd1(x, "instance_variable_" + "defined?", :@zz)
p((s0(x, "instance_variable_" + "get") rescue [$!.class, $!.message]))
p((s0(x, "no_such_" + "name") rescue $!.class))
