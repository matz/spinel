# Methods that keep the plain default of a boxed call: one whose inherited
# builtin takes another count, one with no value for an Integer slot, one that
# yields.
def try
  p yield
rescue NoMethodError => e
  puts e.class
end

[nil, 2.5].each { |x| try { x.succ } }
class Object
  def succ = block_given? ? yield : "nb"
end

St = Struct.new(:a)
class Rational
  def divmod = :own
  def arity = nil
end
[7r/2].each { |x| p x.divmod }
vs = []
vs.each { |x| p "<#{x.arity}>" }
p [->(x) { x }, 5r][1].arity

class Proc
  private
  def uniq = block_given? ? yield : "nb"
end
[[], proc { 6 }].each { |x| try { x.uniq } }
