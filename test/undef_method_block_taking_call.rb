class Foo
  def yy; yield 1; end
  def ww(&b) = b.call(3)
end
m = Foo.new
class Foo; undef_method :yy; undef_method :ww; end
begin; m.yy { |x| p [:yy, x] }; rescue NoMethodError => e; puts e.message; end
begin; m.ww { |x| p [:ww, x] }; rescue NoMethodError => e; puts e.message; end
