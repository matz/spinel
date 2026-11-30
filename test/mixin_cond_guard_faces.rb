# Behind a conditional include, a call and a bare call of one name in one
# method raise their own errors, and a super that finds no method raises
# super's error, or hands the hook a super's reason.
module M; def f = :mf; end
class K
  include M if ARGV.size > 3
  def a
    x = (f() rescue [$!.class, $!.message])
    y = (f rescue [$!.class, $!.message])
    [x, y]
  end
end
p K.new.a

class B; end
class C < B
  include M if ARGV.size > 3
  def f = super
end
p((C.new.f rescue [$!.class, $!.message]))
p C.new.method(:f).super_method

class C2 < B
  include M if ARGV.size > 3
  def f = super
  def method_missing(n, *a) = n == :zz ? :zz : super
end
p((C2.new.f rescue [$!.class, $!.message]))

class C3 < B
  include M if ARGV.size > 3
  def f = super
  def method_missing(n, *a) = [:hook, n]
end
p((C3.new.f rescue [$!.class, $!.message]))
