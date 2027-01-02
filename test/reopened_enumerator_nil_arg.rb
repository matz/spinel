# A nil passed to a method the program gives Enumerator, whose parameter is an Integer otherwise
class Enumerator
  def from(n = 0) = n
  def shown(n = 2) = with_index(n).to_a
end

e = [7, 8].each
p e.from(nil), e.from(3), e.from
p e.shown(nil)
