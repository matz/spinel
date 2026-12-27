# An alias of a method a reopened builtin exception gave parameters takes them.
class StandardError
  def message(x = "dflt", *r, k: 1) = "#{x}#{r}#{k}"
end
class E < ArgumentError
  alias saved message
  def message(*) = "own " + saved("q", 2, k: 3)
end
e = E.new
puts e.saved, e.saved("x"), e.saved("x", k: 5), e.message
