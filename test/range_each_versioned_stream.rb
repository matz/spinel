def read
  p (1..3).map { |x| x + 1 }
end
class Range
  def each = yield(1)
end
read
class Range
  def each = yield(3)
end
read
