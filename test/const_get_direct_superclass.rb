class Base; B1 = :base; end
class K < Base
  K1 = :k
end
s = "B1" + ""
p K.const_get(s)
p K.const_defined?(s)
