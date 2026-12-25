# A boxed receiver's call of an alias gives the nil its method gives.
class C
  def zz(o) = o > 0 ? 7 : nil
  alias foo zz
end
class Time
  def zz(o) = o > 0 ? 0.5 : nil
  alias_method :foo, :zz
end
class Exception
  def zz(o) = o > 0 ? 7 : nil
  alias_method :foo, :zz
end
[C.new, Time.at(0), RuntimeError.new("m")].each do |v|
  p v.foo(1), v.foo(0), v.zz(0)
  x = v.foo(0)
  p x.nil?
end
