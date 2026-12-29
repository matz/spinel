# method_defined? and its family: a word in a subclass that changes an inherited method's visibility gives the
# subclass an entry of its own, and a module or a BasicObject subclass answers none of Object's methods
class Base
  def a; end
  def b; end
  def c; end
  def d; end
  def e; end
  protected def f; end
  private def g; end
  attr_accessor :at
end
class Mid < Base
  private :a, :at
  public :g
  public :c
  protected :b
  public
  private(*%i[d])
  public :to_s
  private :inspect
end
class Leaf < Mid
  public :a
  private :c
  def b; end
end
class Bare < Base; end
module M
  def m1; end
  private def m2; end
end
module N
  include M
  private :m1
  public :m2
end
class UsesN; include N; end
class UsesM
  include M
  private :m1
end
module MF
  module_function
  def mf; end
end
NAMES = %w[a b c d e f g at at= m1 m2 mf to_s inspect nil? initialize puts dup hash instance_variable_get
           initialize_copy respond_to_missing? method_missing none]
def ask(k, n)
  [k.method_defined?(n), k.method_defined?(n, false), k.public_method_defined?(n), k.public_method_defined?(n, false),
   k.private_method_defined?(n), k.private_method_defined?(n, false), k.protected_method_defined?(n),
   k.protected_method_defined?(n, false)].map { |x| x ? 1 : 0 }.join
end
[Base, Mid, Leaf, Bare, M, N, UsesN, UsesM, MF, Kernel, Comparable, Enumerable, Object, BasicObject].each do |k|
  NAMES.each { |n| puts "#{k} #{n} #{ask(k, n)}" }
end
# by a literal, on a class the text names and on a value
p Mid.private_method_defined?(:a, false), Mid.method_defined?(:c, false), Mid.method_defined?(:e, false)
p M.method_defined?(:nil?), M.private_method_defined?(:initialize), N.private_method_defined?(:m1, false)
[Mid, M, N].each { |k| p [k, k.private_method_defined?(:a, false), k.method_defined?(:nil?), k.private_method_defined?(:initialize)] }
module M; def x; end; end
p M.private_method_defined?(:initialize)
p M.method_defined?(:initialize), M.private_method_defined?(:puts), M.private_method_defined?(:initialize_copy), M.method_defined?(:nil?), M.private_method_defined?(:method_missing)
class C; end
p C.private_method_defined?(:initialize), C.private_method_defined?(:method_missing)
class Blank < BasicObject; end
p Blank.private_method_defined?(:initialize), Blank.private_method_defined?(:initialize_copy)
p Kernel.private_method_defined?(:initialize), Kernel.private_method_defined?(:initialize_copy)
module Ik; include Kernel; end
p Ik.private_method_defined?(:initialize_copy), Ik.private_method_defined?(:initialize)
module Ini; private def initialize; end; end
module UsesIni; include Ini; end
p Ini.private_method_defined?(:initialize), UsesIni.private_method_defined?(:initialize), UsesIni.private_method_defined?(:initialize, false)
