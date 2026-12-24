# A local copied into itself (`r = r`, `r = begin; r; end`) adds no row
# to its Array of Arrays: a String pushed into a row a call built, such
# as `s.bytes`, is kept.
def pick(f) = f ? "ab" : nil
r1 = [pick(true)&.bytes]
r1[0] << "x" if r1[0]
p r1
r1 = begin; r1; end
r2 = ["cd".bytes]
r2[0] << "y"
r2 = (r2)
p r2
r3 = [(1..2).to_a]
r3[0] << :z
r3 = r3
p r3
