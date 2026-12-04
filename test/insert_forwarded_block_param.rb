# insert on a boxed receiver, given the method's own block parameter: each
# caller hands nil, a literal block or a Proc, and insert leaves it unused
def ins_fwd(o, *a, &b) = o.insert(*a, &b)
x = [[1, 2], "ab"][ARGV.size]
p ins_fwd(x, 1, 9)
p ins_fwd(x, 1, 8) { }
pr = proc { }
p ins_fwd(x, 1, 7, &pr)
p ins_fwd(x, 1, 6, &nil)
