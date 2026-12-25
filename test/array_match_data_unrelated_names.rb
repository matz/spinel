# Array(m) of a MatchData gives its captures while the program's to_a and
# to_ary, the builtins' included, cannot reach a MatchData.
module Listed
  def to_a = [:listed]
end
class K
  include Listed
end
class Other
  def x = 1
  alias to_ary x
end
class Single; end
class << Single
  def to_ary = [:single]
end
p [1].send(:to_a), [2].public_send(:to_a)
p K.new.to_a, Other.new.to_ary, Single.to_ary
m = "ab".match(/(a)/)
p Array(m)
p ["ab".match(/(a)/)].flat_map { |v| Array(v) }

# MatchData's own singleton methods, and a send of the name as a String
class << MatchData
  def helper = 1
end
p Array("ab".match(/(a)/)), [3].public_send("to_a")
# a send of a send of the name
p [4].public_send(:public_send, :to_a), [5].send(:send, "__send__", :to_a)
p Array("ab".match(/(a)/))
