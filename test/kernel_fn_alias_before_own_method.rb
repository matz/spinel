# An alias of a Kernel function in a class that then defines the name: the alias is still Kernel's
class K1
  alias old Array
  def Array(x) = old(x) + [1]
  def go = p(Array(nil))
end
K1.new.go
class K2
  alias old Float
  def Float(x) = old(x) + 1
  def go = p(Float("3"))
end
K2.new.go
class K3
  alias old Integer
  def Integer(x) = old(x) + 1
  def go = p(Integer("3"))
end
K3.new.go
class K4
  alias old String
  def String(x) = old(x) + "!"
  def go = p(String(3))
end
K4.new.go
class K5
  alias old catch
  def catch(*a, &b) = [old(*a, &b)]
  def go = p(catch(:x) { throw :x, 3 })
end
K5.new.go
class K6
  alias old format
  def format(*a) = "own " + old(*a)
  def go = p(format("%d", 3))
end
K6.new.go
class K7
  alias old loop
  def loop(&b) = [old(&b)]
  def go = p(loop { break 3 })
end
K7.new.go
class K8
  alias old p
  def p(*a) = old(:own, *a)
  def go = p(1)
end
K8.new.go
class K9
  alias old print
  def print(*a) = old("own", *a, "\n")
  def go = print("x")
end
K9.new.go
class K10
  alias old printf
  def printf(*a) = old(*a)
  def go = printf("%d\n", 3)
end
K10.new.go
class K11
  alias old putc
  def putc(x) = old(x)
  def go = putc("a")
end
K11.new.go
class K12
  alias old puts
  def puts(*a) = old("own", *a)
  def go = puts("x")
end
K12.new.go
class K13
  alias old raise
  def raise(*a) = old(ArgumentError, "own")
  def go = (begin; raise "x"; rescue => e; p e, e.backtrace.first[/\d+:in.*/]; end)
end
K13.new.go
class K14
  alias old rand
  def rand(*a) = old(1) + 5
  def go = p(rand)
end
K14.new.go
class K15
  alias old sprintf
  def sprintf(*a) = "own " + old(*a)
  def go = p(sprintf("%d", 3))
end
K15.new.go
class K16
  alias old throw
  def throw(*a) = old(*a)
  def go = p(catch(:x) { throw :x, 3 })
end
K16.new.go
class L0
  alias old exit
  def exit(*a) = old(*a)
  def go = (begin; exit; rescue SystemExit => e; p e.status; end)
end
L0.new.go
class L1
  alias old sleep
  def sleep(x) = old(0) + 7
  def go = p(sleep(9))
end
L1.new.go
class L2
  alias old srand
  def srand(*a) = [old(*a)]
  def go = (srand(3); p srand(4))
end
L2.new.go
class L3
  alias old require
  def require(x) = [old(x)]
  def go = p(require("set").class)
end
L3.new.go
class L4
  alias old system
  def system(*a) = [old(*a)]
  def go = p(system("true"))
end
L4.new.go
