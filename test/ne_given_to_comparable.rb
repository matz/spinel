# spinel: share
# A `!=` that the program gives Comparable answers a class under a builtin that
# takes Comparable again, once its own body is closed or in it: no `super` of
# the program's is written, so none is refused.
class Stamp < Time
  def differs(o) = self != o
end
class Stamp
  include Comparable
end
class Word < String
  include Comparable
end
module Comparable
  def !=(o) = [:given, o]
end
stamp = Stamp.at(0)
p stamp != 1, stamp.differs(2), Word.new("a") != 3
