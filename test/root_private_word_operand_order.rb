# A call that a private word closed runs its receiver and its operands in order, keyword values included, before it raises
class Object; private :methods; end
def mark(x)
  puts x
  1
end
def kv(x)
  puts "kv #{x}"
  x
end
begin
  mark("recv").methods([mark("arg")])
rescue NoMethodError
  puts "NME"
end
begin
  mark("recv2").methods(a: kv(1), b: kv(2))
rescue NoMethodError
  puts "NME"
end
begin
  mark("recv3").methods(kv(3), x: kv(4))
rescue NoMethodError
  puts "NME"
end
