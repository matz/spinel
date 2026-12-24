S = Struct.new(:mem, :other)
class S; private; def priv = 1; end
unless S.method_defined?(:mem, false)
  class S; def mem = :replaced; end
end
p S.new(5).mem
