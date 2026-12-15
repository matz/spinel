# A table of Integer rows built by flat_map, or by concat, narrows to a
# typed table like one built by <<; anything else stays boxed.

# flat_map whose block answers an Array of Integer rows
pal = [1, 2].flat_map { |v| [[v, v + 1]] }
p pal[0][0] + 1
p pal
pal << [9]
p pal.size, pal[2][0]

# over a Range, and in a method
rng = (1..3).flat_map { |v| [[v, v], [v * 2]] }
p rng.map { |r| r.sum }

def neg_pairs(x) = x.flat_map { |v| [[v, -v]] }
np = neg_pairs([3, 4])
p np[1][1]

# concat of literal rows, of a local, several at once, and of itself
cat = []
cat.concat([[1, 2]])
p cat[0][0] + 1
rows = [[5, 6]]
cat2 = []
cat2.concat(rows)
p cat2[0][1] * 2
cat3 = []
ret = cat3.concat([[1, 2]], [[3]])
p ret, cat3.equal?(ret)
self_cat = [[0]]
self_cat.concat(self_cat)
self_cat.concat([[1]], self_cat)
p self_cat

# a block answering other kinds keeps the general Array
mixed = [1, 2].flat_map { |v| [[v, 1.5]] }
p mixed
flat = [1, 2].flat_map { |v| [v, v + 1] }
p flat
strs = []
strs.concat([[1, 2]])
strs.concat([["x"]])
p strs
