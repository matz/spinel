# The same generator must work across a call boundary, including feed.
def consume(e)
  p e.to_a
  p e.each { |x| x.even? }
  p e.next
  e.feed false
  p e.next
  e.feed false
  begin
    e.next
  rescue StopIteration => error
    p error.result
  end
end

class Range
  undef each
end
e = (1..3).partition
class Range
  def each
    yield 9
    yield 8
  end
end
consume(e)
