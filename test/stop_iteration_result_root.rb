# spinel: gc-stress
# A blockless map builds the result Array when iteration ends.
items = [1, 2, 3]
iterator = items.map
p iterator.next
items.clear
begin
  iterator.next
rescue StopIteration => error
  GC.start
  p error.result
end

pairs = [1, 2].map.with_index
p pairs.next, pairs.next
begin
  pairs.next
rescue StopIteration => error
  GC.start
  p error.result
end
