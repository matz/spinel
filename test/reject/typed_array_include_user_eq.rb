# Integer#== hands a compare with a user object to that object's ==, so
# `[1, 2].include?(P.new)` is true in CRuby, and the typed Integer Array's
# search asks it (test/typed_array_user_eq_lookup.rb). This program
# redefines Integer#==, which that search does not call: refused, not
# answered by the object's ==.
class P
  def ==(o) = o == 2
end
class Integer
  def ==(o) = equal?(o)
end
p [1, 2].include?(P.new)
