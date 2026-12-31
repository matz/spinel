require "set"

other = Set.new
[Set.new, Set.allocate, Set.new.clear, Set.new.dup, Marshal.load(Marshal.dump(Set.new))].each do |s|
  s.to_a << :copy
  p s.size, s.delete(:absent).size
  p s.add(1).to_a, s.clear.add(2).to_a, other.size
end

s = Marshal.load(Marshal.dump(Set.new.compare_by_identity))
x = "a"
s << x << x.dup
p s.size, s.include?(x), s.include?(x.dup)
p s.dup.clear.add(3).to_a, s.size

s = Set.new((1..300).to_a)
s.delete_if { |x| s.clear if x == 5; true }
p s.size, s.add(1).to_a, other.empty?
