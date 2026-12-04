# A call on a constant naming a class or module whose class side answers
# nothing (no class method, no accessor, no method_missing) raises
# NoMethodError when it runs, after its arguments are evaluated, as in
# CRuby; a program that never reaches it runs to its end.
class Plain
  def self.real = :real
end
class PlainSub < Plain
end
module PM; end
def arg(x)
  puts "arg #{x}"
  x
end
p PlainSub.real
begin
  Plain.frob(arg(1), k: arg(2))
  puts "not reached"
rescue NoMethodError => e
  p e.message, e.name, e.receiver
end
begin
  PlainSub.frob { puts "block" }
rescue NoMethodError => e
  p e.message
end
begin
  PM.frob
rescue NoMethodError => e
  p e.message
end
x = Plain.frob if ARGV.size > 99
p x
