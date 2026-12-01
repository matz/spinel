# A String literal beside a class with method_missing, where String has a
# method_missing of the program's: the String's call goes to String's hook.
class String
  def method_missing(n, *a) = n == :zork ? "str_mm:#{self}" : super
end
class C
  def method_missing(n, *a) = n == :zork ? :c_mm : super
end
def z(x) = x.zork
p z("abc")
p z(C.new)
def len(x) = x.length
p len("abcd")
p((len(C.new) rescue $!.class))
