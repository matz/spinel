class A; def test = :a; end
class B < A
  undef test
  def test = :b
end
class C < B; def test = defined?(super); end
p C.new.test
p B.new.test
