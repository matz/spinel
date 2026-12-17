# A Set refuses to grow or be replaced while #each walks it, as CRuby's does:
# add of a new member, add?, merge and replace raise RuntimeError, and so do
# reset and compare_by_identity. Adding a member it already holds, delete
# and clear are allowed. The guard covers a nested walk, lifts when the
# walk ends (also by break or a raise), and a copy taken during the walk is
# not under it. A member the block deletes does not make the walk skip the
# next one.
require "set"
s = Set[:a, :b, :c]
[
  [:add, -> { s << 1 }],
  [:add?, -> { s.add?(1) }],
  [:merge, -> { s.merge([1, 2]) }],
  [:merge_held, -> { s.merge([:a]) }],
  [:replace_set, -> { s.replace(Set[1]) }],
  [:replace_array, -> { s.replace([1]) }],
  [:reset, -> { s.reset }],
  [:compare_by_identity, -> { s.compare_by_identity }],
].each do |name, op|
  s.each do |_x|
    begin
      op.call
      puts "#{name}: no error"
    rescue RuntimeError => e
      puts "#{name}: #{e.message}"
    end
    break
  end
end
p s

s.each do |_x|
  s << :a
  p s.add?(:a)
  break
end
s.each do |_x|
  s.each do |_y|
    begin
      s << 1
    rescue RuntimeError => e
      puts "nested: #{e.message}"
    end
    break
  end
  break
end
s.each do |_x|
  t = s.dup
  t << 1
  p t
  break
end
begin
  s.each { |_x| raise ArgumentError, "out" }
rescue ArgumentError
end
s << 1
p s
s.each do |x|
  s.delete(x)
end
p s
s = Set[1, 2, 3]
s.each { |_x| s.clear }
p s
e = Set[1, 2].each
Set[1, 2].each
e.each { |_x| }
p e.class
