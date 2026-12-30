# defined?(base::NAME) on a value asks the value, also for a constant
# that Spinel kept no presence flag for (set once, in a class body).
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

# a constant a mixed-in module may supply keeps its old run-time choice
# (asked before the writes, so the question alone would flag both holders)
def chky(b) = defined?(b::Y)
module MX; Y = "mod"; end
class BaseY; Y = "base"; end
class KY < BaseY
  include MX if ARGV.size == 0
end
p chky(KY), KY::Y
