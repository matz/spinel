# A list of names handed on by many methods of one name (the search asked each of them once a path, 8 of them took
# half a minute to compile), and a name stored by index.
class C1; def initialize(i) = @inner = i; def names = @inner.names; end
class C2; def initialize(i) = @inner = i; def names = @inner.names; end
class C3; def initialize(i) = @inner = i; def names = @inner.names; end
class C4; def initialize(i) = @inner = i; def names = @inner.names; end
class C5; def initialize(i) = @inner = i; def names = @inner.names; end
class C6; def initialize(i) = @inner = i; def names = @inner.names; end
class C7; def initialize(i) = @inner = i; def names = @inner.names; end
class C8; def initialize(i) = @inner = i; def names = @inner.names; end
class C9; def initialize(i) = @inner = i; def names = @inner.names; end
class L
  def names = ["a", "b"]
end
class App
  attr_accessor :a, :b
end
obj = L.new
[C1, C2, C3, C4, C5, C6, C7, C8, C9].each { |k| obj = k.new(obj) }
app = App.new
app.a = 1
obj.names.each { |m| p app.send(m) }

names = ["b="]
names[0] = "#{ARGV[0] || "a"}="
names.each { |m| app.send(m, 5) }
p app.a, app.b
