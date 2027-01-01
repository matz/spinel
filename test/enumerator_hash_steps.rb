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

# An indexed block starts a fresh walk even when next is suspended.
h = {a: 1, b: 2, c: 3}
p h.each_with_index.map { |pair, i| h[:b] = 9 if i == 0; pair }
indexed = h.each_with_index
p indexed.next
p indexed.map { |pair, i| h.delete(:b) if i == 0; [pair, i] }
p indexed.next
p h.each.with_index(4).map { |pair, i| h[:c] = 5 if i == 4; [pair, i] }
p h.each_value.with_index.map { |v, i| h[:c] = 6 if i == 0; v }
p h.each_key.with_index.map { |k, i| h.delete(:c) if i == 0; k }

fresh = {a: 1}
begin
  p fresh.each_with_index.map { |pair, i| fresh[:b] = 2; pair }
rescue RuntimeError => error
  p error.message
end
fresh[:b] = 3
p fresh

# A boxed Hash must not be converted to a copy before taking a side.
def indexed_sides(size)
  h = case size
      when 2 then {1 => 1, 2 => 2}
      when 1 then {1 => 1}
      else {}
      end
  p h.each_value.with_index.map { |v, i| h[2] = 9 if i == 0 && h.key?(2); v }
  p h.each_key.with_index.map { |k, i| h.delete(2) if i == 0; k }
end
indexed_sides(2)
indexed_sides(1)

h = {a: 1, b: 2}
p h.each.with_index(nil).map { |pair, i| h[:b] = 5 if i == 0; [i, pair] }
p h.each_value.each_with_index.map { |v, i| h[:b] = 9 if i == 0; v }
p h.each_with_index.map { |pair| pair }
p h.each_with_index.map { |*args| args }

# The block's results feed the mapping walk, including a stored one.
h = {a: 1, b: 2}
p h.map.with_index { |pair, i| h[:b] = 9 if i == 0; pair }
p h.collect.with_index(2) { |(k, v), i| h[:b] = 7 if i == 2; [v, i] }
mapped = h.map
p mapped.with_index { |pair, i| h[:b] = 6 if i == 0; pair }
h.each_value.with_index { |v, i| h[:b] = 3 if i == 0; p v }
p h.each.with_index { |pair, i| h[:b] = 4 if i == 0; p pair }
p h.map.with_index.map { |pair, i| h[:b] = 5 if i == 0; pair }

def empty_feed(e)
  e.feed(:first)
  begin
    e.next
  rescue StopIteration
    p e.feed(:second)
  end
rescue TypeError
  p :stale
end
empty_feed({}.each)
empty_feed({}.each_key)
empty_feed({}.each_value)

h = {a: 1, b: 2}
h.each.with_index { |pair| h[:b] = 9; p pair }
h.each_pair.with_index { |*args| h[:b] = 8; p args }
h.map.with_index { |pair| h[:b] = 7; p pair }
h.collect.with_index { |*args| h[:b] = 6; p args }
