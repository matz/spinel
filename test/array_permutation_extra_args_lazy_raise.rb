# Array#permutation with no block makes its Enumerator before it counts its
# arguments: given too many it answers the Enumerator, which raises
# ArgumentError when walked; with a block it raises at the call.

e = [1, 2, 3].permutation(1, 2)
p e.class
begin
  e.each { |x| p x }
rescue ArgumentError => ex
  p ex.message
end
begin
  e.to_a
rescue ArgumentError => ex
  p ex.message
end
begin
  [1, 2].permutation(1, 2) { |x| p x }
rescue ArgumentError => ex
  p ex.message
end

def k(t, *a, &b) = t.permutation(*a, &b)
p k([1, 2], 1).to_a
k([1, 2], 2) { |x| p x }
e2 = k([1, 2, 3], 1, 2)
p e2.class
begin
  e2.to_a
rescue ArgumentError => ex
  p ex.message
end
begin
  k([1, 2], 1, 2) { |x| p x }
rescue ArgumentError => ex
  p ex.message
end
