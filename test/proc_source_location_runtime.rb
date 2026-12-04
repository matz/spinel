# Proc#source_location of a Proc only the run time knows -- a block
# parameter, a block kept in an ivar -- is the file and line of the block
# it was built from, as for a literal; a Method's to_proc is its def's, and
# a Symbol's to_proc has none. Two blocks compare as CRuby's do.
class Keeper
  def keep(&block)
    @block = block
  end

  def where = @block.source_location
end

def at(&block) = block.source_location
def m1 = 1

k = Keeper.new
k.keep { 1 }
f, l = k.where
p File.basename(f), l
p at { 2 }[1]
p at(&proc { 3 })[1]
p at(&method(:m1))[1]
p at(&:upcase)
pr = proc { 4 }
p pr.source_location[1], pr.dup.source_location[1]
k2 = Keeper.new
k2.keep { 5 }
p k.where == k2.where, k.where == k.where, k.where == at { 6 }

# A Proc made in a required file reports that file's path as its own
# __FILE__ is, and its line.
require_relative "fixtures/proc_source_location_runtime/lib"
p H2.mk.source_location == [H2::F, 3], H2.lm.source_location == [H2::F, 4], H2.blk == [H2::F, 6]

# A block parameter no block was passed to is nil, and nil has no
# source_location.
p((at rescue $!.class))

# A Proc whose block opens on a later line than its call reports the block's
# line, kept in a variable and run through a block parameter alike.
mp = proc(
) do
  7
end
ml = ->(
  x
) { x }
p mp.source_location[1], ml.source_location[1]
p at(&mp)[1], at(&ml)[1]
p((at(
) do
end)[1])

# A Symbol's to_proc written as a call has no location either.
sp = :upcase.to_proc
sym = :downcase
sq = sym.to_proc
p at(&sp), at(&sq), sp.source_location, sq.source_location
