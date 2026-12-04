# Hash[h] through the Hash class held in a value of more than one type is a
# new Hash of h's pairs: no default proc, no default, not frozen.
h = Hash.new { |hh, kk| hh[kk] = [] }
k = Hash
k = nil if ARGV.size > 99
g = k[h]
p g[:zz], g.default_proc.nil?, h

h = Hash.new(5)
h[:a] = 1
k = [Hash, 1][0]
g = k[h]
p g[:zz], g.default, g
g[:b] = 2
p h, g.equal?(h)

h = {a: 1}.freeze
k = [Hash, 1][0]
p k[h].frozen?

h = Hash.new(5)
def id(v) = v
id(1)
p id(Hash)[h].default
