require "bigdecimal"

a = BigDecimal("1.50")
b = BigDecimal("2.0")
p a.instance_variables, a.instance_variable_get(:@digits)
p a.instance_variable_defined?(:@kind), b.instance_variables
p a.to_s("F"), (a + b).to_s("F")
p a == BigDecimal("1.5"), a.hash == BigDecimal("1.5").hash, a.inspect
p Marshal.load(Marshal.dump(a)), a.dup.instance_variables
