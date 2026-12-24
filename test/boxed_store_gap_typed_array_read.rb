# A store past the end through a boxed name of a typed Array leaves a nil
# gap that the reads of its own name see.
def id(a) = a
b = [1.5]
id(b)[2] = 2.5
b.each { |x| p x }
g = [7.5]
id(g)[0] = 8.5
ARGV.each { g = "s".freeze }
g.each { |x| p x }
c = [3]
id(c)[2] = 4
c.each { |x| p x }
p c.map { |x| x.nil? }
