require "ostruct"
def ap(v, m) = p(v.public_send(m))
def sp(v, m) = p(v.send(m))
ap [{}, 1][ARGV.size], :frozen?
ap [[], 1][ARGV.size], :nil?
ap ["s".dup, 1][ARGV.size], :frozen?
ap [{}, 1][ARGV.size], :empty?
sp [[1, 2], 1][ARGV.size], :itself
sp ["ab", 1][ARGV.size], :hash.then { :class }
k = [:frozen?, :class][ARGV.size]
o = OpenStruct.new(k => 9)
ap o, :frozen?
ap [o, 1][ARGV.size], :frozen?
ap [o, {}][ARGV.size], :nil?
ap [o, "x"][ARGV.size], :to_s
w = [:"zz=", :"yy="][ARGV.size]
def wr(v, m, x) = v.public_send(m, x)
wr o, w, 5
p o.zz
r = [o, {}][ARGV.size]
wr r, w, 6
p o.zz
