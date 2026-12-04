# A call on a Class value that no class or module answers raises
# NoMethodError when it runs, after its arguments are evaluated, as in
# CRuby; a program that never reaches it runs to its end.
def cls(v) = v
def arg(x)
  puts "arg #{x}"
  x
end
p cls(Integer).name
begin
  p cls(Integer).frob(arg(1), arg(2))
  puts "not reached"
rescue NoMethodError => e
  p e.message, e.name
end
k = cls(String)
x = k.frob if ARGV.size > 99
p x
begin
  k.frob { puts "block" }
rescue NoMethodError => e
  p e.message
end
module Mod; end
def mod(m) = m
begin
  mod(Mod).frob
rescue NoMethodError => e
  p e.message
end
begin
  cls(Integer).frob(k: arg(3), **{ z: arg(4) })
rescue NoMethodError => e
  p e.message
end
