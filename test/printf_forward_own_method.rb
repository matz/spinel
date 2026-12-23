class Setup
  def go(...) = printf(...)
  def go_blk(*a) = [1].each { printf(*a) }
  def printf(a, b) = p([a, b])
end
Setup.new.go(9, 10)
Setup.new.go_blk(3, 4)
module Pr
  def printf(*a) = p([:pr, *a])
end
class Inc
  include Pr
  def go(...) = printf(...)
end
Inc.new.go(1, 2, 3)
class Cm
  def self.printf(a) = p([:cm, a])
  def self.go(...) = printf(...)
end
Cm.go(5)
class Plain
  def go(...) = printf(...)
end
Plain.new.go("%d-%s\n", 7, "x")
args = ["%s|%s\n", 1, 2]
printf(*args)
class Fam0
  def go(...) = printf(...)
  def printf(a, b) = [:printf, a, b]
end
x = Fam0.new.go(9, 10)
Kernel.p x
class Fam1
  def go(...) = puts(...)
  def puts(a, b) = [:puts, a, b]
end
x = Fam1.new.go(9, 10)
Kernel.p x
class Fam2
  def go(...) = print(...)
  def print(a, b) = [:print, a, b]
end
x = Fam2.new.go(9, 10)
Kernel.p x
class Fam3
  def go(...) = p(...)
  def p(a, b) = [:p, a, b]
end
x = Fam3.new.go(9, 10)
Kernel.p x
class Fam4
  def go(...) = format(...)
  def format(a, b) = [:format, a, b]
end
x = Fam4.new.go(9, 10)
Kernel.p x
class Fam5
  def go(...) = sprintf(...)
  def sprintf(a, b) = [:sprintf, a, b]
end
x = Fam5.new.go(9, 10)
Kernel.p x
class Fam6
  def go(...) = putc(...)
  def putc(a, b) = [:putc, a, b]
end
x = Fam6.new.go(9, 10)
Kernel.p x
