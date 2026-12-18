# The lock belongs to each source, and ends even if the block raises.
src = {1 => 2}
begin
  {1 => 1}.merge(src) { src[2] = 3 }
rescue RuntimeError => e
  p e.message
end
p src
src[2] = 4
p src

# The next surviving key can move, and its value is read when reached.
s = {a: 1, b: 2, c: 3}
p({a: 0, b: 0}.update(s) do |key, _, value|
  if key == :a
    s.delete(:a)
    s.delete(:c)
    s[:b] = 9
  end
  value
end)

other = {:first => 1, 2 => 2}
begin
  {2 => 0}.merge!(*[other]) { other[:last] = 3 }
rescue RuntimeError => e
  p e.message
end
p other

# A shift in a boxed hash after the table has grown.
many = {:head => 1, 1 => 2}
30.times { |i| many[i] = i }
r = {:head => 0}.merge(many) do |key, _, value|
  many.delete(:head)
  many.delete(2)
  many[1] = 42
  value
end
p r.size, r[1], r[2], r[29]

# The receiver is guarded during a conflict. Removing a key wins over
# the block result. The old value remains live until the block finishes.
h = {a: +"old", 2 => false}
incoming = {a: +"new", 3 => true}
h.update(incoming) do |key, old, value|
  h.delete(key)
  GC.start
  p [old, value]
  value
end
p h

same = {x: 1, y: 2}
p same.merge!(same) { |k, l, r| same.delete(k); l + r }

begin
  {2 => 1}.update(*[other]) { other.replace({2 => 3}) }
rescue RuntimeError => e
  p e.message
end
p other

# transform_values! updates existing keys even though its lowering uses replace.
dst = {a: 1, b: 2}
from = {a: 3, b: 4}
p dst.update(from) { |k, l, r| dst.transform_values! { |v| v + 2 }; l + r }

# Each conflict shifts the next entry into the slot just visited.
moving = {:start => 1, 0 => 2}
40.times { |i| moving[i] = i }
result = moving.merge(moving) do |k, old, value|
  moving.delete(k)
  old + value
end
p moving.empty?, result.size, result[:start], result[39]

# Changing how keys are found would invalidate the snapshot.
src = {1 => :one, :two => 2}
begin
  src.merge(src) { src.rehash }
rescue RuntimeError => e
  puts e.message
end
src.rehash
p src
