# A method that a value's class does not have, called as a condition: the
# NoMethodError comes when the call runs. The program was refused.
def try(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end
try("ternary") { [1].nosuch ? 1 : 2 }
try("if") { if "a".nosuch then 1 else 2 end }
try("elsif") { if false then 1 elsif 1.nosuch then 2 else 3 end }
try("unless") { 3 unless :a.nosuch }
try("while") { while 1.5.nosuch do break end }
try("until") { until({a: 1}.nosuch) do break end }
try("do while") { begin; end while [1].nosuch }
try("parentheses") { ((1..2).nosuch) ? 1 : 2 }
try("and") { ([1].nosuch && true) ? 1 : 2 }
try("or") { (false || [1].nosuch) ? 1 : 2 }
try("not") { !([1].nosuch) ? 1 : 2 }
try("local") { a = [1]; a.nosuch? ? 1 : 2 }
try("argument") { [1].nosuch(puts("runs first")) ? 1 : 2 }
try("receiver") { [puts("runs first")].nosuch ? 1 : 2 }
try("block") { [1].nosuch { 1 } ? 1 : 2 }
try("chain") { [1].nosuch.size ? 1 : 2 }
try("safe navigation") { [1]&.nosuch ? 1 : 2 }
try("in a walk") { [1].select { |x| x.nosuch } }
try("not reached") { [1].size == 9 && [1].nosuch ? 1 : 2 }

try("true") { true.nosuch ? 1 : 2 }
try("comparison") { (1 > 2).nosuch ? 1 : 2 }
try("Enumerator") { [1].each.nosuch ? 1 : 2 }
try("Proc") { proc { 1 }.nosuch ? 1 : 2 }
try("Method") { 1.method(:+).nosuch ? 1 : 2 }
try("Rational") { 1r.nosuch ? 1 : 2 }
try("Complex") { 1i.nosuch ? 1 : 2 }
try("Regexp") { /a/.nosuch ? 1 : 2 }
try("Time") { Time.at(0).nosuch ? 1 : 2 }

# only the arm that is reached
def check(a, on) = (on && a.nosuch) ? 1 : 2
p check([1], false)
