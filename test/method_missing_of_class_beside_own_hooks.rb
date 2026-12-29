# Class's own method_missing, defined after the first calls, beside classes with a hook of their own, a module and builtin classes.
class Inst
  def method_missing(n, *a) = [:inst, n, a]
end
class Own
  def self.method_missing(n, *a) = [:own, n, a]
end
class A; end
module Mo; end
def pick(i) = [A, 5, Inst.new, String, Mo, Own, "s", nil, StandardError][i]
def ask(i)
  p pick(i).zork(i)
rescue NoMethodError => e
  puts e.message
end
def show = 9.times { |i| ask(i) }
show
class Class
  def method_missing(n, *a) = [:klass, name, n, a]
end
show
