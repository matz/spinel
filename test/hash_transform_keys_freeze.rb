# Freezing during the callback prevents insertion. The old key is
# already removed, including when a conflict is being resolved.
h = {a: 1, b: 2}
begin
  h.update(*[{b: 3}]) { h.transform_keys! { |k| h.freeze; k }; 4 }
rescue FrozenError => e
  p e.class
end
p h

stored = {a: 1, b: 2}
walk = stored.transform_keys!
begin
  walk.each { |k| stored.freeze; k }
rescue FrozenError => e
  p e.class
end
p stored

# A Hash frozen before entry is left untouched, as for ordinary delete.
frozen = {a: 1}.freeze
begin
  frozen.transform_keys! { |k| p k; k }
rescue FrozenError
  p :before
end
begin
  frozen.delete(:a)
rescue FrozenError
  p :delete
end
p frozen
