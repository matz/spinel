# defined?(base::NAME) on a value asks the value, also for a constant
# that Spinel keeps no presence flag for (set once, at the top level).
def chk(base) = defined?(base::VERSION)
class A; VERSION = 1; end
class B; end
p chk(A), chk(B)

module Probe
  def self.label(base) = defined?(base::LEVEL)
end
module WithL; LEVEL = nil; end
class Klass; LEVEL = "k"; end
module WithoutL; end
p Probe.label(WithL), Probe.label(WithoutL), Probe.label(Klass)

# the answer before and after the constant is set
module Late; end
p chk(Late)
module Late; VERSION = 2.5; end
p chk(Late)
p A::VERSION, Late::VERSION, Klass::LEVEL
