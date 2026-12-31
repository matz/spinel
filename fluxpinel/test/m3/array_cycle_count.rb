count = Object.new
def count.to_int = 2
bad = Object.new
def bad.to_int = "two"
[count, 1.9, 0, -1, "2", bad, true, 2**70].each do |n|
  seen = []
  begin
    p [1, 2].cycle(n) { |x| seen << x; break if seen.size > 5 }, seen
  rescue TypeError, RangeError => e
    p [e.class, e.message]
  end
end

a = [1, 2]
def a.each = raise("unexpected each")
p a.cycle(nil) { |x| break x }
p a.cycle { |x| p x; a.clear }
p [].cycle { raise }
begin
  [1].cycle(1, 2) { }
rescue ArgumentError => e
  p e.message
end
