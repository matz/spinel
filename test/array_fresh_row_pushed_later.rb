# The Array literal holds one row a builtin returns, and a second row is
# pushed onto the local afterwards. A String pushed onto that second row makes
# it a general Array where it is built; the literal's row stays as it is.
a = ["ab".bytes]
a << "cd".bytes
a[1] << "q"
p a
