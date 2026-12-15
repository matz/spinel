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

# chunk, slice_before and slice_after run their block as the walk reaches
# each element as well: the runs closed before a raise or a break are
# yielded, and a stored one reads what its block reads when it is walked
[[1, 3, 2, 5, -1].chunk { |x| raise ArgumentError, "negative" if x < 0; x.odd? },
 [1, 2, 0, 3, -1].slice_before { |x| raise ArgumentError, "negative" if x < 0; x == 0 },
 [1, 2, 0, 3, -1].slice_after { |x| raise ArgumentError, "negative" if x < 0; x == 0 }].each do |runs|
  runs.each { |r| p r }
rescue ArgumentError => e
  puts e.message
end
calls = 0
[1, 2, 3, 4].chunk { |x| calls += 1; x.even? }.each { |r| break }
p calls
cut = 2
runs = [1, 2, 3].chunk { |x| x >= cut }
cut = 3
p runs.to_a
p [1, nil, 0, 2, 3, 0, 4].chunk { |x| x.nil? ? nil : x == 0 ? :_alone : x == 3 ? :_separator : true }.each { |k, r| p [k, r] }
