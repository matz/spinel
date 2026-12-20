class Range
  def each
    yield 7
    yield 8
  end
end
def total(pr)
  p (1..3).sum(3, &pr)
end
total(nil)
total(proc { |x| x + 1 })
