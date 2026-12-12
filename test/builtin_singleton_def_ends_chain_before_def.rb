# A call of a reopened builtin's own singleton method made before the
# program's `def self.` of that name runs the builtin's, even where a
# top-level def of the name comes first: CRuby's lookup finds the
# builtin's singleton method ahead of Object's and main's.
def t = yield
p t { Kernel.format("%d", 1) }
p Kernel.format("%d", 2)
p t { Math.sqrt(16) }
p t { Integer.sqrt(16) }
def format(*a) = [:top, a]
def sqrt(*a) = [:top, a]
p t { Kernel.format("%d", 3) }
p t { Math.sqrt(25) }
p t { Integer.sqrt(25) }
module Kernel
  def self.format(*a) = [:ks, a]
end
module Math
  def self.sqrt(*a) = [:ms, a]
end
class Integer
  def self.sqrt(*a) = [:is, a]
end
p t { Kernel.format("%d", 4) }
p Kernel.format("%d", 5)
p t { Math.sqrt(36) }
p t { Integer.sqrt(36) }
p format("%d", 6)
