# A when expression returning nil runs once if reached. Its nil does
# not equal false, zero or the first Symbol, nor a Range held by value.
def none = puts("asked")

p(case :first when none then 1 else 0 end)
case false
when none then puts "nil"
when false then puts "false"
end
p(case 0 when none then 1 else 0 end)
p(case 0.0 when none then 1 else 0 end)
p(case (1..2) when none then 1 else 0 end)
p(case false when false, none then 1 else 0 end)

n = 1
n = nil if ARGV.empty?
p(case n when none then 1 else 0 end)
