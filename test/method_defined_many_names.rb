# method_defined? and its family asked by a name the run gives, of classes with many methods each: the class's own,
# inherited, private, protected, undefined, reopened and made by the run
module Shared
  def shared; end
  def <=>(o); 0; end
  def [](i); i; end
  def []=(i, v); end
  def +(o); end
  private def hidden; end
  module_function def helper; end
end
class Base
  include Shared
  def a; end
  def aa; end
  def ab; end
  def b; end
  def b?; end
  def b!; end
  def b=(v); end
  def c; end
  def d; end
  def e; end
  def f; end
  def zed; end
  def Upper; end
  def été; end
  def _under; end
  protected def kept; end
  private def closed; end
  private def initialize; end
end
class Mid < Base
  def zed; end
  def c; end
  private :kept, :b
end
class Leaf < Mid
  undef_method :shared
  undef_method :d
  def self.late! = define_method(:later) { 1 }
  def été=(v); end
end
class Few
  def zed; end
  private def a; end
end
NAMES = %w[shared <=> [] []= + hidden helper a aa ab b b? b! b= c d e f zed zedd ze Upper été été= _under kept closed
           later initialize puts nil? none] << "" << "zed\0x"
def show(k)
  NAMES.each do |n|
    r = [k.method_defined?(n), k.method_defined?(n, false), k.public_method_defined?(n), k.private_method_defined?(n),
         k.protected_method_defined?(n)]
    puts "#{k} #{n.inspect} #{r.map { |x| x ? 1 : 0 }.join}"
  end
end
[Base, Mid, Leaf, Few].each { |k| show(k) }
Leaf.late!
show(Leaf)
