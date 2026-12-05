# E1's initialize is defined twice and a raise in boom may run before or
# after the second: its construction takes the entry over both versions.
# Their super yields, so the entry is no function a raise can call, and
# the raise takes the window's answer instead: with optional parameters
# the constructor would run the last definition whatever has run, so the
# raise is refused at its line (docs/limitations.md).
# spinel: reject-unsupported: a construction of a class whose initialize takes optional parameters
class Base < StandardError
  def initialize(m = "base")
    super("#{m} #{block_given? ? yield : :none}")
  end
end
class E1 < Base
  def initialize(m = "e1") = super("a #{m}")
end
def boom(k, *a)
  raise k, *a
rescue => e
  e.message
end
k = [E1, ArgumentError][ARGV.size]
p boom(k, "x"), boom(k)
class E1
  def initialize(m = "e1") = super("b #{m}")
end
p boom(k, "y"), boom(k)
