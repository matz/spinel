# An attr_reader in a method of a module that A and B extend acts on each
# class that calls the method. D, a subclass of B, defines the name and
# calls super, which finds nothing until B.install runs. The call is
# refused, as it is when a subclass of the first extending class calls
# super. CRuby prints "before: NoMethodError", then nil, false and true.
module M
  def install
    attr_reader :x
    nil
  end
end
class A; extend M; end
class B; extend M; end
class D < B
  def x
    super
  end
end
begin
  p D.new.x
rescue NoMethodError => e
  puts "before: #{e.class}"
end
B.install
p D.new.x
p A.method_defined?(:x), B.method_defined?(:x)
