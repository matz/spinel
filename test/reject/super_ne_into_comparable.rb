# spinel: reject-unsupported: K.!=: a `super` into the `!=` the program gives Comparable is not supported
# String includes Comparable, whose `!=` comes ahead of BasicObject's (CRuby
# prints :hit). No lookup past String finds it: refused, rather than answered
# by BasicObject's.
module Comparable
  def !=(o) = :hit
end
class K < String
  def !=(o) = super
end
p(K.new("a") != "a")
