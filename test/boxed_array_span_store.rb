# A range store, a start and length store or a store with a key of two
# classes, through a local that holds a String Array constant or another
# Array, stores into the constant: the local and the constant are one Array,
# as in CRuby. Same for the result of a const_get with a run-time name.
def pick_key(n) = n > 5 ? "bad" : 0

C1 = ["a", "b", "c"]
a = ARGV.length > 3 ? [1] : C1
a[0..0] = [:x]
p C1
C2 = ["a", "b", "c"]
b = ARGV.length > 3 ? [1] : C2
b[0..0] = :x
p C2
C3 = ["a", "b", "c"]
c = ARGV.length > 3 ? [1] : C3
c[0, 1] = [:x]
p C3
C4 = ["a", "b", "c"]
d = ARGV.length > 3 ? [1] : C4
d[0, 1] = :x
p C4
C5 = ["a", "b", "c"]
e = ARGV.length > 3 ? [1] : C5
e[pick_key(ARGV.length)] = :x
p C5
C6 = ["a", "b", "c"]
f = ARGV.length > 3 ? [1] : C6
f.fill(:f)
p C6

D1 = ["d", "e"]
D2 = ["f"]
name = ARGV.length > 0 ? "D2" : "D1"
g = Object.const_get(name)
g[pick_key(ARGV.length)] = :x
p D1
Object.const_get(name)[0..0] = [:r]
Object.const_get(name)[1, 1] = :s
p D1
Object.const_get(name).fill(7)
p D1, D2

# a store of the Array's own class leaves the Array as it was typed
E1 = [1, 2]
h = ARGV.length > 3 ? nil : E1
h[0..0] = [5]
h[1, 1] = 7
p E1

F1 = ["a", "b"]
F2 = ["c"]
other = ARGV.length > 0 ? "F2" : "F1"
Object.const_get(other).map! { |s| s.size }
p F1
Object.const_get(other).replace([:r, 2])
p F1, F2

# a boxed constant behind the run-time name
$src = ["a"]
G1 = ARGV.length > 5 ? 1 : $src
G2 = ["o"]
boxed = ARGV.length > 5 ? "G2" : "G1"
Object.const_get(boxed)[0] = :x
p $src, G1
Object.const_get(boxed) << 2
Object.const_get(boxed)[0..0] = [:r]
p $src, G1, G2
