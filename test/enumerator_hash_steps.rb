h = {a: 1, b: 2}
keys = h.each_key
p keys.next
h.delete(:b)
begin
  p keys.next
rescue StopIteration => stop
  p stop.result
end
h[:c] = 3
p keys.to_a
values = h.each_value
p values.next
h[:c] = 4
p values.next
indexed = h.each_with_index
p indexed.next
h[:c] = 5
p indexed.next
m = h.map
p m.next
m.feed(:first)
h[:c] = 6
p m.peek
p m.next
m.feed(:second)
begin
  m.next
rescue StopIteration => stop
  p stop.result
end
p h.each_value.map { |v| h[:c] = 7 if v == 1; v }
p h.each_key.map { |k| h.delete(:c) if k == :a; k }

def pause(h, how)
  e = h.each
  e.next
  e.rewind if how == 1
end
def abandoned(h, how)
  pause(h, how)
  3.times { GC.start }
  h[:a] = 9
  p h
  h[:b] = 2
  p :inserted
rescue RuntimeError
  p :iterating
end
abandoned({a: 1}, 1)
abandoned({a: 1}, 0)

# A derived walk must use the same live cursor as its source.
h = {a: 1, b: 2}
e = h.each.with_index(1)
p e.next
h[:b] = 9
p e.next
keys = h.each_key.with_index
p keys.next
h.delete(:b)
begin
  p keys.next
rescue StopIteration => stop
  p stop.result
end

begin
  deferred = {a: 1}.each_with_index(1)
  p :made
  p deferred.next
rescue ArgumentError => error
  p error.message
end
