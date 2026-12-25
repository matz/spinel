# spinel: reject-subclass: comparing a number with a value of class Regexp, for which the program defines ==, is not supported
# A second pass of the loop runs after the reopening.
2.times do
  p(1 == /a/)
  class Regexp
    def ==(o) = true
  end
end
