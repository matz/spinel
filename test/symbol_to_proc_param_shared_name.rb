# to_proc on the parameter of a program class's method a builtin also
# answers (`<<`): a Symbol a call passes with a receiver converts through
# its method name, and a Proc as it is, beside an Array's `<<` that takes
# Symbols, some made at run time, and an Integer.
class Queue2
  def initialize = @out = []
  def <<(task)
    run(&task)
    self
  end
  def run(&b) = @out << b.call("ab")
  def out = @out
end
q = Queue2.new
q << :upcase
q << ->(s) { s * 2 }
q << :reverse
p q.out
names = []
names << :a
names << "b#{names.size}".to_sym
names << 3
p names
