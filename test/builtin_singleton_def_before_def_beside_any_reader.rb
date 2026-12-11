# A reader of a name only the run knows (`%i[...].map { |n| ... }`) leaves
# a reopened builtin's class method late where the builtin's own singleton
# method answers the name: a call before the `def self.` runs the builtin's.
def t = yield
p((t { Kernel.format("%d", 7) } rescue $!.class))
p((t { Math.sqrt(16) } rescue $!.class))
module Kernel
  def self.format(*a) = [:ks, a]
end
module Math
  def self.sqrt(*a) = [:ms, a]
end
p((t { Kernel.format("%d", 7) } rescue $!.class))
p((t { Math.sqrt(16) } rescue $!.class))
p %i[format sprintf].map { |n| Kernel.respond_to?(n) }
