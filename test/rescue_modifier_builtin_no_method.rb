# A NoMethodError raised on a builtin value, rescued where the rescued value
# is used, in a program that reads no Symbol
p 5.foo rescue p $!
begin
  p 5.foo
rescue => e
  p e
end
x = (5.0.pow("x") rescue $!)
p x
puts((nil.bar rescue "rescued"))
