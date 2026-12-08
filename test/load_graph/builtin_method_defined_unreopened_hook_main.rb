# Unreopened builtin class values held in variables must preserve builtin-owned
# initialize* hook answers for own-only (inherit = false) queries.

class PlainForInitHook; end

k_str = String
k_int = Integer
k_ker = Kernel
k_pln = PlainForInitHook

p [
  k_str.private_method_defined?(:initialize, false),
  k_str.private_method_defined?(:initialize_clone, false),
  k_int.private_method_defined?(:initialize, false),
  k_ker.private_method_defined?(:initialize_clone, false),
  k_pln.private_method_defined?(:initialize, false),
  k_pln.private_method_defined?(:initialize, true),
]

cn = ARGV.empty? ? "String" : "Array"
hook1 = ARGV.empty? ? :initialize : :initialize_copy
hook2 = ARGV.empty? ? :initialize_copy : :initialize
kd = Object.const_get(cn)
p [
  kd.private_method_defined?(hook1),
  kd.private_method_defined?(hook1, false),
  kd.private_method_defined?(hook2),
  kd.private_method_defined?(hook2, false),
]
