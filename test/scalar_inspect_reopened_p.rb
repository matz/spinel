# p of a value whose class the program reopens inspect on, typed or boxed.
class Integer; def inspect = "I"; end
class NilClass; def inspect = "N"; end
class TrueClass; def inspect = "T"; end
class Symbol; def inspect = "S"; end
class Float; def inspect = "F"; end
p 3, nil, true, :a, 1.5
p nil
p 3
p true
p :a
p 1.5
p [3, nil, true, :a, 1.5]
p [3], [nil], [true], [:a], [1.5]
p({ a: 3 })
puts nil.inspect, 3.inspect
puts "#{3.inspect}"
x = nil
p x
def m = nil
p m
def n = p
n
p
S = Struct.new(:a)
p S.new(3)
