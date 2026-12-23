def run; p (1..3).map { |x| x + 1 }; end
run
class Range
  def each
    yield 0
  end
end
run
class Range
  def each
    yield 1
  end
end
run
