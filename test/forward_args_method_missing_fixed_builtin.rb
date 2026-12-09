class H
  def method_missing(name, ...)
    name == :foo ? "abc".include?(...) : super
  end
end
class Other
  def method_missing(name, *args) = args
end
h = H.new
p h.method_missing(:foo, "b")
begin
  h.unknown(2)
rescue NoMethodError => e
  p e.name, e.args
end

begin
  h.unknown
rescue NoMethodError => e
  p e.args
end
begin
  h.unknown(1, 2)
rescue NoMethodError => e
  p e.args
end
begin
  h.unknown(1, key: 2) { raise "unexpected yield" }
rescue NoMethodError => e
  p e.args
end
p h.foo("c") { raise "unexpected yield" }
begin
  h.foo("a", "b")
rescue ArgumentError
  p :wrong_count
end
begin
  h.foo
rescue ArgumentError
  p :missing_argument
end
begin
  h.unknown(key: 3)
rescue NoMethodError => e
  p e.args
end
