# spinel: gc-minor
class Range
  def each
    i = 0
    while i < 80
      yield i
      i += 1
    end
  end
end

p (1..3).sum { |i|
  GC.start if i == 2
  Array.new(10) { |j| j.to_s }
  Rational(i, 2)
}
