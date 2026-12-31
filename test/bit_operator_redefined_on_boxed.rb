# & | ^ a program redefines on a builtin class, on a value whose class only the run tells
class TrueClass; def &(o) = [:tand, o]; end
class Integer; def |(o) = [:ior, o]; end
class NilClass; def ^(o) = [:nxor, o]; end
def v(i) = [true, false, 6, nil, [1, 2]][i]
p v(0) & 1, v(1) & true, v(2) & 3, v(3) & 1, v(4) & [2]
p v(0) | nil, v(1) | 1, v(2) | 1, v(3) | 1, v(4) | [3]
p v(0) ^ true, v(1) ^ 1, v(2) ^ 3, v(3) ^ 1
