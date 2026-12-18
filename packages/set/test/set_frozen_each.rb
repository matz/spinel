# Iterating over a frozen Set, or freezing a Set during #each, does not
# raise FrozenError from the iteration counter.
require "set"

s = Set[1, 2, 3].freeze
out = []
ret = s.each { |x| out << x }
p [:each, out, ret.equal?(s)]
p [:map, s.map { |x| x * 10 }]

nested = []
s.each do |x|
  s.each { |y| nested << [x, y] if x == y }
end
p [:nested, nested]

begin
  s.each { s << 4 }
  puts "add_frozen: no error"
rescue FrozenError => e
  puts "add_frozen: #{e.class}"
end

s2 = Set[:a, :b]
out2 = []
s2.each do |x|
  out2 << x
  s2.freeze
end
p [:freeze_during_each, out2, s2.frozen?, s2.dup.add(:c).to_a]

s3 = Set[:x, :y]
out3 = []
s3.each do |x|
  s3.each do |y|
    out3 << [x, y]
    s3.freeze
    break
  end
end
p [:freeze_during_nested_each, out3, s3.frozen?]
