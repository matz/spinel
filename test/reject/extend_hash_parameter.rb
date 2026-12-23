# spinel: reject-unsupported: Object#extend is not supported by AOT compilation
# The receiver is a parameter: what it holds is not read off the program.
module M
  def hi = 1
end
def mix(o) = o.extend(M)
p mix({ a: 1 }).hi
