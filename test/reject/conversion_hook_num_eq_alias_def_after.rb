# spinel: reject-subclass: comparing a number with a value of class String, for which the program defines ==, is not supported
# A def through an alias after the compare adds nothing there: the define_method == still makes the compare refused.
class String
  define_method(:==) { |o| true }
end
p(1 == "x")
S = String
class S
  def ==(o) = true
end
