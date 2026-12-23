class Range
  def each = yield(9)
end
class B
  def to_proc
    puts "converted"
    proc { 0 }
  end
end
begin
  (1..3).sum(0, MISSING)
rescue => e
  p e.class
end
b = B.new
begin
  (1..3).sum(0, 1, &b)
rescue => e
  p e.class
end
