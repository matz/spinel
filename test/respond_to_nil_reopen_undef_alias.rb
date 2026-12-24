class NilClass
  undef_method :to_a
  alias_method :qq, :to_s
  def respond_to_missing?(n, p = false) = n == :zz
end
x = [nil, 5].first
p x.respond_to?(:to_a), nil.respond_to?(:to_a)
p x.respond_to?(:qq), nil.respond_to?(:qq)
p x.respond_to?(:zz), nil.respond_to?(:zz)
