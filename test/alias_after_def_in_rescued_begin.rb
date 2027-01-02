# An alias behind a statement that may raise, of a def in the same begin
class T
  begin
    Integer("3")
    def n(x = 2, *r, k: 1, &b) = [x, r, k, b&.call]
    alias_method :m, :n
    def n = :second
    alias o n
  rescue ArgumentError => e
    puts e.message
  end
end
t = T.new
p t.m(5, 6, k: 7) { 8 }, t.n, t.o, t.m
class U
  def n = :outer
  begin
    def n = :inner
    Integer("x")
    alias m n
  rescue ArgumentError
    puts "skipped"
  end
end
p U.new.n, U.new.respond_to?(:m)
class X
  Integer("4")
  def n = :x
  alias m n
  Integer("z")
  alias o n
rescue ArgumentError
  puts "late"
ensure
  puts "ensure"
end
p X.new.m, X.new.respond_to?(:o)
class << self
  begin
    Integer("3")
    def q = 1
    alias r q
  rescue ArgumentError
  end
end
p r
module Mo
  begin
    Integer("3")
    def n = :mo
    alias m n
  rescue ArgumentError
  end
end
class UsesMo; include Mo; end
p UsesMo.new.m
class V
  begin
    Integer("3")
    def n = @n ||= 4
    alias m n
    def set = @n = 9
  rescue ArgumentError
  end
end
v = V.new
v.set
p v.m, v.method(:m).name
require "json"
class Loads
  begin
    require "json"
    def dump = JSON.generate([1])
    alias_method :to_text, :dump
  rescue LoadError
    def dump = "none"
  end
end
p Loads.new.to_text
