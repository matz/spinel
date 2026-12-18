# The old value survives the block, but its deleted entry stays absent.
h = {:a => "old".dup, 2 => 2}
h.merge!({:a => 3, 4 => 5}) do |key, old, value|
  h.delete(key)
  30.times { ("new" + value.to_s).dup }
  p old
  value
end
p h

typed = {a: "old".dup, b: 2}
typed.update({a: 3}) do |key, old, value|
  typed.delete(key)
  30.times { ("new" + value.to_s).dup }
  p old
  value
end
p typed
