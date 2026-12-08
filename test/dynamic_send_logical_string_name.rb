# A send whose name is a logical operator over a String element and a
# literal (`ARGV[0] || "name"`), on a receiver boxed as one of several
# kinds
k = [Integer, String][ARGV.size]
p k.public_send(ARGV[0] || "name")
v = [1, "s"][ARGV.size]
p v.send(ARGV[0] || "class")
p v.public_send(ARGV[1] && "x" || "to_s")
