# spinel: reject-subclass: comparing a number with a value of class Method, for which the program defines ==, is not supported
# Integer#== asks a Method for the == the program gives it (CRuby answers
# true here).
class Method
  def ==(o) = true
end
m = method(:puts)
p(1 == m)
