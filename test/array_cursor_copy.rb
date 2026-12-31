a = [1, 2]
e = a.each
p e.dup.next
p e.peek
begin
  p e.clone.next
rescue TypeError => error
  p error.message
end
p e.next
begin
  p e.dup.next
rescue TypeError => error
  p error.message
end
p e.next
begin
  p e.clone.next
rescue TypeError => error
  p error.message
end
begin
  e.next
rescue StopIteration
  a[0] = 4
  p e.dup.next
end
e.rewind
p e.clone.next
e = [].each
begin
  e.next
rescue StopIteration
  p e.dup.to_a
end

# A feed before the first yield belongs only to the original cursor.
a = [1, 2]
e = a.each
e.feed(:a)
p e.clone.feed(:b)
begin
  e.feed(:c)
rescue TypeError
  p :pending
end

# Generator-backed copies also start with an empty feed slot.
e = Enumerator.new { |y| y << 1 }
e.feed(1)
p e.clone.feed(2)
p e.dup.feed(3)
begin
  e.feed(4)
rescue TypeError
  p :pending
end

# Wrong arity is reported on the first pull. Size still follows the Array.
a = [1, 2]
e = a.each_with_index(1)
p e.size
a << 3
p e.size
begin
  e.next
rescue ArgumentError => error
  p error.message
end
