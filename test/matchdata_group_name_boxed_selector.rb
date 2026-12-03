# MatchData readers with a group name (a Symbol or a String) held in a
# value of more than one type: the name selects the group, as a literal
# name does, rather than being converted as an index.

md = /(?<a>x)(?<b>y)/.match("xy")
s = [:b, 1][0]
p md.begin(s), md.end(s), md.offset(s), md.match_length(s), md[s]
p md.byteoffset(s), md.bytebegin(s), md.byteend(s), md.match(s)
t = :a
t = nil if ARGV.size > 99
p md.begin(t), md.end(t), md.offset(t), md.match_length(t), md[t]
i = [1, :a][0]
p md.begin(i), md.end(i), md.offset(i), md.match_length(i), md[i]
m = md
m = nil if ARGV.size > 99
p m.begin(s), m.end(s), m.offset(s), m.match_length(s), m[s], m.match(s)
p m.begin(:a), m.end("b"), m.offset(:b), m.match_length("a")
md2 = /(?<a>.)(.)(?<a>\d+)(\d)/.match("THX1138.")
n = ["a", 1][0]
p md2.begin(n), md2.end(n), md2.offset(n), md2.match_length(n), md2[n]
p md2.begin("a")
u = [:c, 1][0]
begin; md.begin(u); rescue IndexError => e; p e.message; end
begin; md.offset(u); rescue IndexError => e; p e.message; end
z = [nil, 1][0]
begin; md.begin(z); rescue TypeError => e; p e.message; end
begin; md.match_length(z); rescue TypeError => e; p e.message; end
o = /(x)(y)?/.match("x")
k = [2, :q][0]
p o.begin(k), o.end(k), o.offset(k), o.match_length(k)
