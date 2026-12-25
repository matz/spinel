class A; def foo = 1; end
class B; def foo = 2; end
[A.new, B.new, 3].each do |o|
  m = :bar
  begin; p o.method(m).call; rescue NameError => e; puts e.class, e.message; end
end
begin; p A.method(:nope).call; rescue NameError => e; puts e.class, e.message; end
