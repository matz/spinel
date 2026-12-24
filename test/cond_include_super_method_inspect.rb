module M; def f = :mf; end
class B; end
class C < B
  include M if ARGV.size > 3
  def f = super
end
p C.new.method(:f).super_method
p C.new.f rescue p $!.class
