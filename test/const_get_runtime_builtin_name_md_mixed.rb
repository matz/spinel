# method_defined? on a builtin class from a run-time Object.const_get
# returns CRuby's result for a literal name where another call in the
# program passes its name as a value.
k = Object.const_get(ARGV[0] || "String")
p k.method_defined?(:upcase), k.method_defined?(:between?), k.method_defined?(:baz)
p k.method_defined?((ARGV[1] || "upcase").to_sym)
p k.public_method_defined?("between?")
