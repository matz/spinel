# A blockless find or detect on a value read out of a container, chained
# with .each { }: the block goes to find, with its ifnone callable or not.
def id(v) = v
id("emi") if ARGV.size > 99
fp = -> { "none" }
p id([1, 2, 3]).find(fp).each { |x| false }
p id([1, 2, 3]).find(fp).each { |x| x > 1 }
a = [[1, 2, 3], nil][0]
p a.find.each { |v| v > 1 }
p a.detect.each { |v| v > 2 }
p a.find.each { |v| v > 5 }
e = a.find(-> { 0 })
p e.each { |v| v > 5 }
h = [{ a: 1, b: 2 }, 1][0]
p h.find.each { |k, v| v > 1 }
