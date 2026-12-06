# transform_keys! through self in a method added to Hash changes the key
# kind of the caller's Hash, as on a local Hash (ActiveSupport's
# stringify_keys! and symbolize_keys!)
class Hash
  def stringify_keys! = transform_keys!(&:to_s)
  def symbolize_keys! = transform_keys! { |key| key.to_sym rescue key }
  def values_to_s! = transform_values!(&:to_s)
  def stringify_again! = stringify_keys!
end

h = { a: 1, b: 2 }
p h.stringify_keys!, h
g = { "a" => 1, 2 => 3 }
p g.symbolize_keys!, g
n = { 1 => 2 }
n.stringify_again!
p n
v = { "a" => 1 }
p v.values_to_s!, v
s = { "a" => 1 }
p s.stringify_keys!
