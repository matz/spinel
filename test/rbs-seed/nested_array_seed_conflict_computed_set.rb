# The nested seed conflict of nested_array_seed_conflict.rb, in a class a
# computed-name instance_variable_set reaches: the slot is never narrowed
# there, but its rows still meet the seed and the conflict is refused, not
# warned about. The Makefile checks the refusal, so this never runs.
# spinel: rbs-seed-check
class SeedConflictComputedSet
  def initialize(n)
    @a = Array.new(n) { Array.new(0, 0) }
  end
  def go
    @a[0] << 1
    p @a[0][0]
  end
end
t = SeedConflictComputedSet.new(2)
t.go
t.instance_variable_set("@" + "a", [[2]]) if ARGV.size > 5
