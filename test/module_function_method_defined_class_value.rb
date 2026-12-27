# method_defined? and its kin on a module held in a variable, of its own
# module functions
module M
  def f = 1
  def g = 2
  def h = 3
  module_function :f, :g
  public :f
end
class C; include M; end
class D; end
def ask(k, n) = [k.method_defined?(n), k.public_method_defined?(n), k.private_method_defined?(n), k.method_defined?(n, false)]
[M, C, D].each { |k| [:f, :g, :h, :nope].each { |n| p [k, n, ask(k, n)] } }
p M.f, M.g, C.new.f
module Section
  module_function
  def a = 1
  def b? = true
end
p [M, Section].map { |k| k.private_method_defined?(ARGV.empty? ? :a : :f) }
p [M, Section].map { |k| k.private_method_defined?(ARGV.empty? ? :b? : :f) }
# a class method of the module is none of its instance methods
module Own
  def self.f = 4
end
p [Own, M].map { |k| k.method_defined?(ARGV.empty? ? :f : :g) }, Own.f
