cut = 2
groups = [1, 2, 3].slice_when { |left, right| left >= cut }
cut = 1
p groups.to_a

caller = Fiber.current
groups = [1, 2, 3].slice_when { |left, right| !Fiber.current.equal?(caller) }
p groups.to_a
p groups.peek
p groups.next
groups.rewind
p groups.next

indexed = groups.with_index
p indexed.to_a
p indexed.next
p groups.each_slice(2).each {}.equal?(groups)

groups = [1, 2].chunk_while { raise "unexpected predicate" }
p groups.inspect.include?("Enumerator::Generator")
p groups.first(0)

# each written on the call runs its block as each run closes, so the runs
# before a raising predicate, or before a break, are yielded and no more
begin
  [1, 2, 0, 3, -1].slice_when { |a, b| raise ArgumentError, "negative" if b < 0; b < a }.each { |r| p r }
rescue ArgumentError => e
  puts e.message
end
calls = 0
[1, 2, 4, 5].chunk_while { |a, b| calls += 1; b == a + 1 }.each { |r| break }
p calls
p [3, 1].slice_when { |a, b| b < a }.each { |r| p r }
