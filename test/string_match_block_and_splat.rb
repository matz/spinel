# String#match with a block runs it with the MatchData and answers its
# value (nil where nothing matched), written out or handed on as `&b`; a
# splat into match or match? spreads by its length; match? and bytesplice
# leave a block unused.

p("hello".match("l") { |m| m[0] * 2 })
p("hello".match("z") { |m| 1 })
p("hello".match(/l(l)/) { |m| m[1] })

def mt(t, x, &b) = t.match(x, &b)
p mt("hello", "l")
p(mt("hello", "l") { |m| m.pre_match })
pr = proc { |m| m[0].upcase }
p("hello".match(/e/, &pr))

def mt_splat(t, *a) = t.match(*a)
p mt_splat("hello", "l")
p mt_splat("hello", /x/)

def mq_splat(t, *a) = t.match?(*a)
p mq_splat("hello", "l")

def mq(t, x, &b) = t.match?(x, &b)
p mq("hello", "l")
p(mq("hello", "z") { |m| raise "not called" })

def bs(t, x, y, z, &b) = t.bytesplice(x, y, z, &b)
p bs("hello".dup, 0, 2, "XY")
p(bs("hello".dup, 1, 1, "E") { raise "not called" })
