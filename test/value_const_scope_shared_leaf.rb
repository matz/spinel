# A constant holding a class value (`Par = (c ? Foo : nil)`) used as a
# scope names the leaf its class holds, when other classes share the leaf.
class Foo; end
class Foo::Helper; end
class Bar; class Helper; end; end
module Tools; class Helper; end; end
Par = (ARGV.size < 100 ? Foo : nil)
p Par::Helper
Two = (ARGV.size < 100 ? Bar : Foo)
p Two::Helper
Nope = (ARGV.size > 100 ? Foo : nil)
begin
  p Nope::Helper
rescue TypeError => e
  p e.message
end
Other = (ARGV.size < 100 ? String : nil)
begin
  p Other::Helper
rescue NameError => e
  p e.message
end
