class A
  def method_missing(n, *a) = super([n, 1][0], 1)
end
class B
  def method_missing(n, *a) = super((nil; n), 1)
end
class C
  def method_missing(n, *a) = super((Object.new; n), (n = :changed))
end
class D
  def method_missing(n, *a) = super([n][0])
end
class E
  def method_missing(n, *a)
    super(a.empty? ? n : a[0], *a)
  end
end
class F
  def method_missing(n, *a) = super([n, :x][1], 2, 3)
end
class G
  def method_missing(n, *a) = super(["s"][0], 1)
end

[A, B, C, D, E, F].each do |k|
  begin
    k.new.foo
  rescue NoMethodError => e
    p [k, e.name, e.args, e.message]
  end
end
begin
  E.new.bar(:baz, 7)
rescue NoMethodError => e
  p [e.name, e.args, e.message]
end
begin
  G.new.foo
rescue ArgumentError => e
  p e.message
end
