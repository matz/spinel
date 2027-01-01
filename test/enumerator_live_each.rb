# Each block must see the element at the time it is yielded. The block's
# walk starts at the beginning and does not consume the external cursor.
a = [10, 20]
p a.each.sum { |v| a[1] = 0 if v == 10; v }
a = [1, 2, 3]
e = a.each
p e.next
p e.map { |v| a[1] = 8 if v == 1; v }
p e.next
p a.to_enum.select { |v| a.pop if v == 1; true }
p a.each.filter_map { |v| a << 4 if v == 1; v }
p a.each.reduce(0) { |sum, v| a[1] = 0 if v == 1; sum + v }

h = {a: 10, b: 20}
p h.each.map { |k, v| h[:b] = 0 if k == :a; v }
p h.each.sum { |k, v| h[:b] = 5 if k == :a; v }
p h.each_pair.map { |k, v| h.delete(:b) if k == :a; v }
h = {a: 1, b: 2}
begin
  h.each.map { |k, v| h[:c] = 3; v }
rescue RuntimeError
  p :iterating
end
h[:c] = 4
p h
e = h.each
p e.peek
h[:b] = 7
p e.next
p e.next
h.delete(:c)
begin
  p e.next
rescue StopIteration => stop
  p stop.result
end
h[:d] = 5
e.rewind
p e.next
begin
  h[:e] = 6
rescue RuntimeError
  p :iterating
end

# A block that leaves early must release the Hash insertion guard.
h = {a: 1, b: 2}
p h.each.map { |k, v| break v }
h[:c] = 3
p h.each.any? { |k, v| k == :b }
h[:d] = 4
p h
e = h.each
p e.next
p e.feed(42)
p e.peek
p e.feed(43)
p e.next
p e.next
p e.feed(44)
p e.next

def walk_pair(pair)
  original = pair ? [1, 2] : []
  x = original.each
  x.map { |v| original[1] = 4 if v == 1; v }
end
p walk_pair(true)
p walk_pair(false)

h = {a: 1}
e = h.each
p e.dup.next
p e.peek
begin
  p e.dup.next
rescue TypeError
  p :active
end
p e.next
begin
  e.next
rescue StopIteration
  p e.clone.next
end

def boxed_pair(key)
  original = case key
             when 1 then {1 => 1, 2 => 2}
             when 2 then {1 => 1}
             when 3 then {}
             else raise 'unexpected'
             end
  x = original.each_pair
  p x.map { |k, v| original[2] = 4 if k == 1 && original.key?(2); v }
end
boxed_pair(1)
boxed_pair(2)
boxed_pair(3)

a = [1, 2]
p a.each.with_index(3).map { |v, i| a[1] = 9 if i == 3; [v, i] }
