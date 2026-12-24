MEMS = [:mem, :other]
S = Struct.new(*MEMS)
unless S.method_defined?(:mem, false)
  class S; def mem = :replaced; end
end
p S.new(5).mem
