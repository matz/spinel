# The #to_a of a Range subclass that is taken away, where the program
# reopens Range#each: the row falls to the to_a that each gives.
class Range
  def each
    yield 41
    self
  end
end
class Span < Range
  def to_a = [5]
end
def spread(x) = [*x]
span = Span.new(1, 3)
p spread(span)
class Span
  remove_method :to_a
end
p spread(span).length
