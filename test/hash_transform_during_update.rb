h = {a: 1, b: 2}
begin
  h.update(*[{b: 3}]) do
    h.transform_values! { |v| h.delete(:a) if v == 2; v * 10 }
    4
  end
rescue RuntimeError => e
  p e.message
end
p h
k = {a: 1, b: 2}
begin
  k.update(*[{a: 3}]) do
    k.transform_keys! { |key| p key; key }
    4
  end
rescue RuntimeError => e
  p e.message
end
p k
f = {a: 1, b: 2}
begin
  f.update(*[{a: 3}]) do
    f.transform_keys! { |key| f.freeze; key }
    4
  end
rescue RuntimeError => e
  p e.class
end

# Updating an existing key during iteration is allowed, even when the
# next write to a new key must raise.
m = {a: 1, b: 2}
begin
  m.update(*[{a: 3}]) do
    m.transform_keys! { |key| p key; :b }
    5
  end
rescue RuntimeError => e
  p e.message
end
p m

# A stored enumerator has the same deletion and insertion boundaries.
[false, true].each do |collide|
  h = {a: 1, b: 2}
  walk = h.transform_keys!
  begin
    h.update(*[{a: 3}]) do
      walk.each { |key| p key; collide ? :b : key }
      5
    end
  rescue RuntimeError => e
    p e.message
  end
  p h
end
