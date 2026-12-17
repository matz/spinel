# spinel: reject-subclass: prepend of the builtin module Comparable under a condition only the run time decides is not supported
# A prepend of a builtin module under a condition the run decides: refused,
# as the include is.
class Rank
  prepend Comparable if ARGV.size > 5
  def <=>(o) = 0
end
p Rank.new == Rank.new
