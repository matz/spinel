class Range
  def each = yield(9)
end
def raise(*args)
  puts "shadow"
end
begin
  (1..3).sum(0, 1)
rescue => e
  p e.class
end
