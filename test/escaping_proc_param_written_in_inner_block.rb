# A proc literal that leaves where it is written (an object's to_proc, a
# method's value) takes what its callers pass in a parameter that a block
# inside it assigns, also where that block does not run.
class Conv
  def to_proc = proc { |a| ARGV.each { a = [nil] }; [1, a] }
end
p "s".instance_exec(5, &Conv.new)
class Conv2
  def to_proc = proc { |a| ARGV.each { a = [nil] }; a }
end
p "s".instance_exec(5, &Conv2.new)
t = Conv2.new.to_proc
p t.call(6), "s".instance_exec(7, &t), [8].map(&t)
def mk = proc { |a| ARGV.each { a = [nil] }; a }
u = mk
p "s".instance_exec("str", &u)
def run(&b) = b.call(9)
p run(&Conv2.new)
class Conv3
  def to_proc = proc { |a| [1].each { a = "z" }; [1, a] }
end
p "s".instance_exec(5, &Conv3.new)
