# An insert or an unshift stores a row as a push does: an Integer row put
# into an Array[Array[Float]] table that way contradicts the seed and is
# refused, where the table was kept boxed with only a warning. The Makefile
# checks the refusal, so this never runs.
# spinel: rbs-seed-check
class SeedConflictInsertTable
  def initialize
    @a = [[1.5]]
  end

  def go
    @a.insert(0, [1, 2])
    @a.unshift([3])
    p @a.length
  end
end
SeedConflictInsertTable.new.go
