# Kernel.readlines takes a separator and a limit: more is an ArgumentError where the call runs, in an arm of a
# conditional typed by File.readlines too.

def t
  p yield
rescue ArgumentError => e
  puts e.class, e.message
end
t { Kernel.readlines("a", 1, 1, 1) }
t { readlines("a", 1, 1) }
class Q
  def f(r, a) = r == IO ? IO.readlines(a, 1, 1, 1) : r == Kernel ? Kernel.readlines(a, 1, 1, 1) : ["x"]
end
p Q.new.f(1, "a")
t { Q.new.f(Kernel, "a") }
t { Q.new.f(IO, "a") }
def arg(i)
  p i
  i
end
begin
  Kernel.readlines(arg(1), arg(2), arg(3), arg(4))
rescue ArgumentError => e
  puts e.message
end
