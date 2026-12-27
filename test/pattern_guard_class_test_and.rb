# `v.is_a?(K) && rhs` where v can never be a K: rhs never runs, so a call
# it makes that v's class does not answer is no error, in a guard and in an
# expression; `v.is_a?(K) || rhs` where v is always a K likewise.
r = case [1, 2, 3]
    in x if x.is_a?(Integer) && x > 0 then :ok
    else :no
    end
p r
a = [1, 2]
p(a.is_a?(Integer) && a > 0)
h = {k: 1}
p(h.is_a?(Hash) || h > 0)
s = "x"
p(s.is_a?(String) && s.size)
