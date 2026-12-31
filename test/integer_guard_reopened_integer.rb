# spinel: int64
# A method the program adds to Integer still answers behind is_a?(Integer).
class Integer
  def twice = "int#{self * 2}"
end
class Other
  def twice = 4.5
end
def t(x) = x.is_a?(Integer) ? x.twice : "no"
[1, Other.new, 2**66].each { |v| p t(v) }
