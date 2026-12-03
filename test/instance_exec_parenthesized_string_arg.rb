# A String handed to instance_exec (or another call with a block) as the
# value of a statement list in parentheses, `(f; @s)`, is that String:
# an append in the block shows in the variable, as it does for `@s`
# alone. The statements before it run first.

def f(x) = (puts "f #{x}"; x)

class B
  def initialize = @s = +"s"
  def m(t) = (yield; t << "m")
  def run
    instance_exec((0; @s)) { |t| t << "1" }
    instance_exec(*[(0; @s)]) { |t| t << "2" }
    instance_exec(@s) { |t| t << "3" }
    instance_exec((f(1); (f(2); @s))) { |t| t << "4" }
    instance_exec([(0; @s)]) { |a| a[0] << "5" }
    instance_exec({k: (0; @s)}) { |h| h[:k] << "6" }
    instance_exec(1, (f(3); @s)) { |_, t| t << "7" }
    m((0; @s)) { }
    Object.new.instance_exec((0; @s)) { |t| t << "8" }
    p @s
  end
end
B.new.run

$g = +"g"
Object.new.instance_exec((0; $g)) { |t| t << "1" }
Object.new.instance_exec(*[(0; $g)]) { |t| t << "2" }
p $g

s = +"l"
instance_exec((0; s)) { |t| t << "1" }
instance_exec(*[(0; s)]) { |t| t << "2" }
p s

# a copy stays a copy
c = +"c"
instance_exec((0; c.dup)) { |t| t << "x" }
instance_exec((0; c + "")) { |t| t << "y" }
p c
