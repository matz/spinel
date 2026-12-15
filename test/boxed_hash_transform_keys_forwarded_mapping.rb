class Other
  def transform_keys(*a, &b) = :other
end
def map(receiver, *args, &block) = receiver.transform_keys(*args, &block)
p map(Other.new, {a: :x}) { :z }
p map({a: 1, b: 2}, {a: :x}) { :z }
p map({a: 1, b: 2}, {a: nil}) { false }
p map({a: 1, b: 2}, {a: :x})
class Mapping
  def to_hash = {b: :t}
end
p map({a: 1, b: 2}, Mapping.new) { :z }
begin
  map({}, nil) { :never }
rescue TypeError => e
  p e.message
end
