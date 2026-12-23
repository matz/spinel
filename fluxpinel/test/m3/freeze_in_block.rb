# A block that freezes the receiver of an in-place method: the next change
# of the receiver is a FrozenError, and the receiver keeps its elements.
def try(label, r)
  n = 0
  res = begin
    x = yield(r, -> { n += 1; r.freeze })
    x.equal?(r) ? :self : x
  rescue => e
    [e.class, e.message]
  end
  p [label, res, r, n]
end

# merge! and update: a key in both Hashes
[:merge!, :update].each do |m|
  try(m, { a: 1, b: 2 }) { |h, f| h.send(m, { a: 9 }) { f.(); 7 } }
  try(m, { a: 1, b: 2 }) { |h, f| h.send(m, { a: 9, b: 8 }) { f.(); 7 } }
  try(m, { a: 1, b: 2 }) { |h, f| h.send(m, { a: 9, z: 8 }) { f.(); 7 } }
  try(m, { a: 1, b: 2 }) { |h, f| h.send(m, { z: 1, a: 9, b: 8 }) { |k, _, _| f.() if k == :b; 7 } }
  try(m, { a: 1, b: 2 }) { |h, f| h.send(m, { z: 9 }, { b: 8 }) { f.(); 7 } }
  try(m, { a: 1 }) { |h, f| h.send(m, h) { f.(); 7 } }
  try(m, { a: 1 }) { |h, f| h.send(m, { a: 9 }) { f.(); break 5 } }
end
# merge changes a copy
try(:merge, { a: 1, b: 2 }) { |h, f| h.merge({ a: 9, b: 1 }) { f.(); 7 } }

# the other in-place methods of a Hash
[:transform_values!, :transform_keys!].each do |m|
  try(m, { a: 1, b: 2 }) { |h, f| h.send(m) { f.(); 7 } }
end
filters = [:select!, :filter!, :keep_if, :reject!, :delete_if]
filters.each do |m|
  [true, false].each do |r|
    try([m, r], { a: 1, b: 2 }) { |h, f| h.send(m) { f.(); r } }
  end
end

# an Array, and one of Strings from the runtime
filters.each do |m|
  [true, false].each do |r|
    try([m, r], [3, 1, 2]) { |a, f| a.send(m) { f.(); r } }
    try([m, r], [3, 1, 2]) { |a, f| a.send(m) { |v| f.() if v == 2; r } }
    try([m, r], "abc".chars) { |a, f| a.send(m) { f.(); r } }
  end
end
[:map!, :collect!].each do |m|
  try(m, [3, 1, 2]) { |a, f| a.send(m) { f.(); 7 } }
  try(m, [3, 1, 2]) { |a, f| a.send(m) { |v| f.() if v == 2; v + 1 } }
  try(m, "abc".chars) { |a, f| a.send(m) { |v| f.() if v == "b"; v * 2 } }
  try(m, [3, 1, 2]) { |a, f| a.send(m) { f.(); break 3 } }
end
try(:sort_by!, [3, 1, 2]) { |a, f| a.sort_by! { |v| f.(); v } }
try(:uniq!, [3, 1, 3]) { |a, f| a.uniq! { |v| f.(); v } }
try(:fill, [3, 1, 2]) { |a, f| a.fill { |i| f.(); i } }

# map! stores each element before the next call of the block
a = [1, 2, 3]
p a.map! { |v| break :out if v == 3; v * 10 }, a
a = [1, 2, 3]
begin
  a.map! { |v| raise "x" if v == 2; v.to_s }
rescue RuntimeError => e
  p e.message, a
end
a = [1, 2, 3]
p a.map! { |v| v == 3 ? a[0] : v * 10 }
a = [1, 2, 3, 4]
p a.map! { |v| a.pop if v == 1; v * 2 }
a = "abc".chars
p a.map! { |v| v == "b" ? 1 : v.to_sym }
