S = Struct.new(:mem)
unless S.method_defined?(:mem, false)
  class S; def mem = :over; end
end
p S.new(1).mem
