class W; def pick(x) = x > 0 ? x * 3 : nil; end
def helper(x = 1) = x == 0 ? nil : x * 2
nm = "pi" + "ck"
w = W.new
p [w.public_send(nm, 5), w.send(nm, -1)]
