# ENV handed out by a method, iterated with a block whose statement is
# a modifier-if push read by tap: compiles and runs as CRuby.
def e = ENV
r = []
e.each { |k, v| (r << v if k == "SPX_UNSET_NAME_W").tap { } }
p r

n = 0
e.each { |k, v| (n += 1 if k == "SPX_UNSET_NAME_W").tap { } }
p n
