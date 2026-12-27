# Every Hash a compare_by_identity call reaches is built as one that carries
# the identity mode, however the call is spelled or the Hash is held.
p({}.__send__([:compare_by_identity, :itself][ARGV.size]))
k = +"x"
h = {}.compare_by_identity
s = h.public_send([:slice, :itself][ARGV.size], k)
p s.compare_by_identity?
a = +"a"
b = +"a"
g = {}
g[a] = 1
g.compare_by_identity
g[b] = 2
p g.size, g[a], g[b]
def fill(x, k) = x[k] = 3
t = {}.compare_by_identity
fill(t, +"q")
fill(t, +"q")
p t.size
@iv = {}
@iv.compare_by_identity
@iv[+"z"] = 1
@iv[+"z"] = 2
p @iv.size
m = { 1 => "a" }
m.compare_by_identity
m[1] = "b"
p m, m.compare_by_identity?
box = [{}, 1][0]
box.compare_by_identity
box[+"w"] = 1
box[+"w"] = 1
p box.size, box.compare_by_identity?
