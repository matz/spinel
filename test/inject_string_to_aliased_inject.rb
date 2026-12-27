# A String handed to an inject or reduce made by alias, alias_method, define_method or as a singleton stays a String.
class C
  def echo(x) = x
  alias inject echo
end
class D
  def echo(x) = x
  alias_method :reduce, :echo
end
class F
  define_method(:inject) { |x| x }
end
class G
  def self.inject(x) = x
  def self.reduce(a, x) = [a, x]
end
o = Object.new
o.define_singleton_method(:reduce) { |x| x }
p C.new.inject("+"), D.new.reduce("gcd"), F.new.inject("+"), G.inject("+"), G.reduce(1, "gcd"), o.reduce("max")
p [1, 2].inject("+"), [12, 18].inject("gcd")
