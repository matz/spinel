h = Hash.new { 'Paris' }
h.default_proc = nil
p h.default_proc
p h[:city]
x = (h.default_proc = nil)
p x
g = {}
g.default_proc = nil
p g[1]
g = {1 => 2}
g.default_proc = nil
p g[5]
s = {'a' => 1}
s.default_proc = nil
p s['z']
