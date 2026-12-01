# Array[*a] with a splat of an Array built at run time makes the Array of
# its elements, whatever their count, as Array.[] does.
a = [1, 2, 3]
a << 4
p Array[*a]
p Array[*(1..3).to_a]
b = %w[x y z].map(&:upcase)
p Array[*b]
p Array[0, *a, 9]
e = []
p Array[*e]
p Array[*[1, 2]]
