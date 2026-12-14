# A reader of the Float end still constructs the entire Range once.
def lower(fail = false)
  puts :lower
  raise "stop" if fail
  1
end

def upper
  puts :upper
  2.5
end

p (lower..upper).end
p (lower...upper).last
begin
  p (lower(true)..upper).end
rescue RuntimeError => e
  puts e.message
end

span = (1..2.5)
p span.end, span.last

values = [1]
0.upto(1) do |i|
  p (values[i]..2.5).end, (values[i]...2.5).last
  r = (values[i]..2.5)
  p r.begin, r.to_s
end

mixed = [1, nil]
0.upto(1) do |i|
  p (mixed[i]..2.5).end, (mixed[i]...2.5).last
end

def min_lower
  puts :min_lower
  -9223372036854775808
end

p (min_lower..-1.0e20).end
p (min_lower..-1.0e20).last
empty = (min_lower..-1.0e20)
p empty.to_a, empty.include?(-9223372036854775808), empty.exclude_end?
seen = []
empty.each { |x| seen << x }
for x in empty
  seen << x
end
p seen, empty.size, empty.min(2), empty.max(2), empty.reduce(0) { |a, x| a + x }, empty.map {}
p (-9223372036854775808).clamp(-9223372036854775808..-9.21e18)

def max_two(r)
  r.max(2)
rescue TypeError => e
  e.message
end

open_f = (values[1]..2.5)
p(begin; open_f.size; rescue TypeError => e; e.message; end)
p(begin; open_f.last(2); rescue TypeError => e; e.message; end)
p max_two(open_f)
p open_f.eql?(..2.5), (..2.5).eql?(open_f), ({ (..2.5) => :ok }[open_f])
