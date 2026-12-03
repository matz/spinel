# Array#product, #combination and #permutation with a block answer their
# receiver, also one held in a value of more than one type.
arr = [1, 2]
p arr.product([3]) { }.equal?(arr)
p [arr, 1][0].product([3]) { }.equal?(arr)
b = [arr, 1][0]
p b.product([3], [4]) { }.equal?(arr)
p b.combination(1) { }.equal?(arr)
p b.permutation(1) { }.equal?(arr)
p b.permutation { }.equal?(arr)
p b.repeated_combination(1) { }.equal?(arr)
seen = []
r = b.product([:x]) { |pr| seen.push(pr) }
p seen, r
r.push(3)
p arr
s = [["a", "b"], nil][0]
p s.combination(2) { |c| p c }.equal?(s)
