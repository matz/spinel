# t.send(:sort_by) { } where t may be Arrays of several kinds, in a program with a top-level def sort_by.
def sort_by(*x) = [:top, x]

def sorted(t) = t.send(:sort_by) { |v| -v }
p sorted([3, 9, 5])
p sorted([1.5, 2.5])
p sorted([])

[[3, 9], [1.5, 2.5], 1..3].each do |t|
  p t.__send__(:sort_by) { |v| -v }
  r = t.send(:sort_by) { |v| -v }
  p r.first, r.size
end

p sorted([1, 2]).map { |v| v * 2 }
p [3, 9].send(:sort_by) { |v| -v }
p sort_by(1)
