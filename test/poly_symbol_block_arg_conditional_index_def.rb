# A block argument that may be a Symbol, read through a program `[]` defined
# under a condition on a receiver that may be a Hash: each Symbol the arms
# pass reaches the block, the second arm's too.
class Outer
  if ARGV.size < 100 then def [](v) = v else :sym end
end

class Plain
  def [](v) = v
end

r = [1].empty? ? {} : Outer.new
p ["Ab"].map(&(ARGV.size > 5 ? r[:upcase] : r[:downcase]))
p ["Ab"].map(&(ARGV.size > 5 ? r[:downcase] : r[:upcase]))
x = ARGV.size > 5 ? r[:swapcase] : r[:reverse]
p ["Ab"].map(&x)
p ["Ab"].map(&(up = { k: up }.fetch(:k); up ? r[:upcase] : r[:downcase]))

q = [1].empty? ? {} : Plain.new
p ["Ab"].map(&(ARGV.size > 5 ? q[:upcase] : q[:downcase]))
