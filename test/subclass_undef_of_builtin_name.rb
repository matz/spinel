# a subclass's undef of a method whose name Kernel has too: the superclass's own call finds none
class Base
  def puts(s) = s.size
  def format(s) = "f#{s}"
  def go(x) = puts(x)
  def fmt(x) = format(x)
  def print = 4
  def pr = print
end
class A < Base; undef_method :puts; undef print; end
class B < A; def puts(s) = "b"; end
class C < Base; undef format if ARGV.empty?; end
class D < Base; undef format if ARGV.any?; end
class E < Base
  undef puts
  def method_missing(n, *a) = "mm #{n} #{a.size}"
end
class F < Base
  undef_method :puts
  def go(x) = super
end
[Base, A, B, C, D, E, F].each do |k|
  o = k.new
  p((o.go("abc") rescue $!.message), (o.fmt(1) rescue $!.message), (o.pr rescue $!.message))
end
p A.new.respond_to?(:puts), A.method_defined?(:puts), Base.new.respond_to?(:puts)

class Loader
  def require(s) = s.size
  def go(path) = require(path)
end
class NoLoader < Loader; undef_method :require; end
[Loader, NoLoader].each { |k| begin; p k.new.go("title"); rescue NoMethodError => e; puts e.message; end }
begin; p NoLoader.new.go("title"); rescue NoMethodError => e; puts e.message; end
