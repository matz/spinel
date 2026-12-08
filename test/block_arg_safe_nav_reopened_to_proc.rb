# A `&` literal of a builtin class whose to_proc the program redefines,
# on a `&.` call, which holds the operand in a temp of its own: the
# literal is converted through the program's to_proc, as CRuby does.
class Integer
  def to_proc = proc { |v| v * self }
end
class Array
  def to_proc = proc { |v| v + first }
end
def use(r) = r&.map(&3)
def add(r) = r&.map(&[10])
p use(nil)
p use([1, 2])
p add(nil)
p add([1, 2])
