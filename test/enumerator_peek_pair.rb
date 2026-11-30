indexed = Enumerator.new { |y| y.yield(:a) }.with_index
indexed.peek.clear
p indexed.peek_values
p indexed.next_values
item = [1, 2]
singleton = Enumerator.new { |y| y.yield(item) }
p singleton.peek.equal?(item)
p singleton.next_values.first.equal?(item)

# A lazy predicate may change its pair without changing another walk.
stored = [10, 20].each.with_index
p stored.lazy.select { |pair| pair.pop; pair.pop; true }.map { |*args| args }.force
p stored.next
p stored.lazy.map { |*args| args }.force
stored.rewind
stored.take(1).first.clear
stored.to_a.first.clear
p stored.next
stored.rewind
stored.with_index.next.first.clear
p stored.next
