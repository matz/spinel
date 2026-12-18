# A conflict yields the stored Strings, including via a rest parameter.
left = {1 => +"a"}
right = {1 => +"b"}
merged = left.merge(right) do |_, old, incoming|
  old << "!"
  incoming << "?"
  incoming
end
p left, right, merged
merged[1] << "."
p right

a = {"k" => +"A"}
b = {"k" => +"B"}
a.merge!(b) { |_, old, incoming| old << "x"; incoming << "y"; old }
p a, b
a.update(b) { |_, *pair| pair[0] << "!"; pair[1] << "?"; "done" }
p a, b
