def consume(e)
  p e.each { |x| p x; x == 22 ? "bad" : 0 }
end

e = (1..3).minmax_by
class Range
  def each
    yield 11
    yield 22
  rescue ArgumentError
    p :rescued
    yield 33
  ensure
    p :done
  end
end
consume(e)
