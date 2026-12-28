# spinel: reject-subclass: comparing a number with a value of class Symbol, for which the program defines ==, is not supported
# A bare class R in class << self makes a class of the singleton class: Integer's == stays the builtin's.
R = Integer
class << self
  class R
    def ==(o) = :own
  end
end
class Symbol
  def ==(o) = true
end
p(1 == :a)
