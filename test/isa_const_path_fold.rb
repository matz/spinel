# Statement-level is_a? / kind_of? / instance_of? folds constant paths
# (e.g. M::A, M::Mod, ::Integer) while leaving runtime-subtyped Enumerator
# and IO handles to runtime evaluation.
module M
  module Mod; end
  class A
    include Mod
    def a_val = "a"
  end
  class B
    def b_val = "b"
  end
end

def check_a(x)
  if x.is_a?(M::B)
    x.b_val
  elsif x.is_a?(M::Mod)
    x.a_val
  else
    "other"
  end
end

puts check_a(M::A.new)

n = 42
puts(n.is_a?(::Integer) ? "int" : "not-int")
puts(n.is_a?(::String) ? "str" : "not-str")
puts(n.is_a?(M::A) ? "ma" : "not-ma")

# Enumerator::Chain and Enumerator::Product share TY_ENUMERATOR at runtime
e = [1].each.chain([2])
puts(e.is_a?(Enumerator::Chain) ? "chain" : "not-chain")
puts(e.instance_of?(Enumerator) ? "exact-enum" : "not-exact-enum")
puts(e.is_a?(::Enumerator) ? "enum" : "not-enum")
plain_e = [1].each
puts(plain_e.instance_of?(::Enumerator) ? "plain-exact" : "not-plain-exact")

# IO handles determine File vs IO at runtime
f = File.open("/dev/null")
puts(f.is_a?(::File) ? "file" : "not-file")
puts(f.instance_of?(::IO) ? "exact-io" : "not-exact-io")
f.close
