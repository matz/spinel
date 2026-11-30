# each with a block on a blockless gsub's or gsub!'s Enumerator held in a
# boxed slot runs the substitution with that block: gsub answers the new
# String, gsub! changes the receiver and answers it, or nil when nothing
# matched.
s = "abcb".dup
e = s.gsub!(/b/)
e = :sym if ARGV.size > 99
p e.each { |m| m.upcase }
p s
t = "abcb".dup
g = t.gsub(/b/)
g = :sym if ARGV.size > 99
p g.each { |m| m * 2 }
p t
u = "a.b.c".dup
h = u.gsub!(".")
h = :sym if ARGV.size > 99
p h.each { |m| "-" }
p u
v = "xyz".dup
n = v.gsub!(/q/)
n = :sym if ARGV.size > 99
p n.each { |m| "!" }
p v
w = "a1b22".dup
d = w.gsub(/\d+/)
d = :sym if ARGV.size > 99
p d.each { |m| (m.to_i * 3).to_s + $~[0] }
x = "ab".dup
z = x.gsub(//)
z = :sym if ARGV.size > 99
p z.each { |m| "<#{m}>" }
@iv = "hello".dup
k = @iv.gsub!(/l/)
k = :sym if ARGV.size > 99
p k.each { |m| "L" }
p @iv
