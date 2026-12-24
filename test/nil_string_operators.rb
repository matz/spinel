# A String that is nil has no `+` and no relational operator: NoMethodError,
# whatever the operand, and after the operand ran.
class A; attr_accessor :name; end
class Z; def to_str = "z"; end
A.new.name = "s"
o = A.new
a = ["s"]
w = "q"
def side = (puts("side"); "a")

def shown
  p yield
rescue NoMethodError, TypeError, ArgumentError => e
  p e.class, e.message
end

shown { o.name + 1 }
shown { o.name + nil }
shown { a[3] + true }
shown { o.name + [1] }
shown { o.name + "x" }
shown { o.name < "a" }
shown { o.name > w }
shown { a[3] <= w.dup }
shown { o.name >= 1 }
shown { o.name < Z.new }
shown { o.name < side }

o.name = "b"
shown { o.name + "x" }
shown { o.name < "c" }
shown { o.name >= side }
shown { o.name < Z.new }
shown { o.name + 1 }
shown { o.name < 1 }

# the operand runs before the error
def boom = raise(IndexError, "boom")
un = A.new
begin
  un.name < boom
rescue IndexError => e
  p e.message
end
shown { un.name < (puts("in"); "q") }
shown { un.name > (ARGV.empty? ? side : "b") }
shown { un.name <= [puts("in")] }
shown { un.name >= (puts("in"); 1) }
