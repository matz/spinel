# spinel: reject-unsupported: `include` of a module named by an expression
module D1; end
class K
  M = [D1]
  include(*M)
end
p K.include?(D1)
