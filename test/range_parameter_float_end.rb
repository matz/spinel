# All these values walk by Integers. Their endpoints can still differ.
def read_end(r) = r.end
def read_last(r) = r.last
def read_max(r) = r.max
def through(r)
  copy = r
  p read_end(copy), read_last(copy), read_max(copy), copy.minmax, copy.last(1)
end

through(1..3)
through(Range.new(1, 2.5))
through(1..3.0)
through(4..2.5)
p read_end(1..)
begin
  read_last(1..)
rescue RangeError => e
  puts e.message
end
begin
  p read_max(1...2.5)
rescue TypeError => e
  puts e.message
end
