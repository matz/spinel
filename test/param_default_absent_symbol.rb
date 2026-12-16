def m(p = (omitted = true; 5)) = [p, omitted]
p m, m(:__sp_absent), m(7), m(nil)

def l(x = ($_ = 1), y = 2) = [x, y, $_]
p l, l(:__sp_absent), l(3, :__sp_absent), l(3)

def k(a, b = (seen = true; a * 2)) = [a, b, seen]
p k(1), k(1, :__sp_absent), k(1, 4)
