# A bare call of a method a module the main object extends holds answers
# its Integer with its nil.
module M
  def `(c) = (!ARGV.any? ? c.size : nil)
end
extend M
p `echo hi`
module N
  def g(c) = (c.empty? ? nil : c.size)
end
extend N
p g("abc")
p g("")
x = g("") || -1
p x
