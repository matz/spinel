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
