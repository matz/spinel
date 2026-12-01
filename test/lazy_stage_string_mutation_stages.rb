# Each lazy stage up to the first that replaces the element hands its block
# the String the source holds, which an in-place change changes.
s = +"abc"
[s].lazy.map { |x| x << "!" }.first
p s
t = +"q"
a = [t, +"r"]
a.lazy.select { |x| x.upcase!; true }.to_a
p a, t
b = [+"m", 1]
b.lazy.map { |x| x.is_a?(String) ? x.concat("?") : x }.force
p b
u = +"w"
[u].lazy.with_index.map { |x, i| x << i.to_s }.to_a
p u
e = [+"e1", +"e2"].each
e.lazy.map { |x| x << "+" }.to_a
