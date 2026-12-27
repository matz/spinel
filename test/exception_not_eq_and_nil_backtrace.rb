# A rescued exception's own != wins over a reopened class's, and a reader an
# exception class is reopened with leaves nil to Object's.
class Object
  def backtrace = :obj
end
class StandardError
  def !=(o) = :std
  def backtrace = ["std"]
end
class My < ArgumentError
  def !=(o) = "my"
end
def get(k, m = "a")
  raise k, m
rescue Exception => x
  x
end
x, y, z = get(KeyError), get(My), get(NotImplementedError)
p x != 1, y != 1, z != 1, z != z
p [x, y, z].map { |v| v != 1 }
p x.backtrace, x.cause.backtrace, $!.backtrace, z.backtrace.class, x.cause&.backtrace
