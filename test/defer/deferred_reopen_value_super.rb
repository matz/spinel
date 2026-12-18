# Compiled with --defer-refusals: a super in a reopened Range method that
# reaches Object's or Kernel's method, or answers by identity, raises
# NotImplementedError where it is reached, after its explicit argument and
# its block argument have run in order. One in a branch that never runs
# leaves the method answering, also where the method hands on its own block.
# Without the flag it is refused.
# spinel: defer-refusals: 4:start R R arg block raised arg blk
# spinel: defer-message: super in a reopened Range method
class Range
  def to_s(&b) = ($never ? super(&b) : "R")
  def equal?(o) = super((puts "arg"; o), &(puts "block"; nil))
  def instance_exec(*a, &b) = super((puts "arg"; 1), &(puts "blk"; b))
end
puts "start"
puts (1..2).to_s { 1 }
puts (3..4).to_s
begin
  (1..2).equal?(1..2)
rescue NotImplementedError
  puts "raised"
end
(1..2).instance_exec { |x| puts x }
puts "unreached"
