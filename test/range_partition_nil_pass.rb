class Range
  def each
    p :walk
    yield 11
  end
end
fn = nil
e = (1..3).partition(&fn)
p :ready, e.class
p e.to_a
