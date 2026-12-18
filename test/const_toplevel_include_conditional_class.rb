# A class opened under a condition the run decides, holding a constant and
# a nested module with a constant of the same name: a top-level include of
# the module runs after the class did, so a bare read at the top level
# finds the module's constant, as it does with the class opened plainly.
if !ARGV.any? then class P
  D = 2
  module A
    D = 1
  end
end end
include P::A
p D
p P::D
p P::A::D
