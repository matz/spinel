class Range
  def each
    yield 42
  end
end
acc = []
(1..3).each { |x| acc << x }
p acc
