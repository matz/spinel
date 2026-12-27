# A module prepended to Kernel that defines a function of Kernel's: a bare call runs it, and its super runs Kernel's own.
# (a module's own singleton method of the name is on no chain of the calls)
module Helper
  def self.puts(*) = nil
end
module N
  def puts(*a)
    super("n:", *a)
  end
  def p(*a)
    Kernel.puts("p of #{a.size}")
    a[0]
  end
  def format(*a) = "f:" + super
  def Integer(x) = super + 1
  def String(x) = "s:" + super(x)
  def raise(*a) = super(ArgumentError, "mine")
  def sleep(x) = super(0) + x
  def loop = super { yield }
  def warn(*a) = puts("w", *a)
  def plain_n = :plain
end
module Kernel
  prepend N
end

puts "a", ["b"]
puts
p 1, 2
print format("%03d", 5), "\n"
print Integer("41"), " ", String(3), " ", sleep(1), "\n"
begin
  raise "x"
rescue => e
  puts e.class, e.message
end
i = 0
loop { i += 1; break if i > 3 }
print i, "\n"
warn "z"
class Q
  def go = format("%d", 7)
  def puts(*a) = super("Q", *a)
  def g2 = puts("in Q")
end
print Q.new.go, " ", plain_n, " ", 3.plain_n, "\n"
Q.new.g2
Kernel.puts "not prepended"
$stdout.puts "io"
def later = puts("later")
later
