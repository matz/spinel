# An object defining to_sym (used by warn(category:)) and ==, with no to_str,
# must not match a String via String#== or Array#include? (row 12 is to_sym,
# row 13 is the to_str probe).
class SymOnly
  def to_sym = :deprecated
  def ==(other) = true
end

Warning[:deprecated] = false
obj = SymOnly.new
warn("quiet", category: obj)
p ["x", nil].include?(obj)
p ("x" == obj)
p (obj == "x")
