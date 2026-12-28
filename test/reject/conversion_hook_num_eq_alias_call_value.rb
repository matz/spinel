# spinel: reject-subclass: comparing a number with a value of class Symbol, for which the program defines ==, is not supported
# R = mk may bind R to any class: the alias def does not say that Integer's own == runs.
$VERBOSE = nil
class Own; end
def mk = Own
R = Integer
R = mk
class R
  def ==(o) = :own
end
class Symbol
  def ==(o) = true
end
p(1 == :a)
