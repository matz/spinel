# An alias of an Object method (respond_to?, dup, equal?, is_a?) in a class
# of the program, called on an object read out of a mixed Array.
class K0
  def known = 1
  alias orig0 respond_to?
  alias copy0 dup
end
k = [K0.new, []][0]
p((k.orig0(:known) rescue $!.class))
p((k.copy0.class rescue $!.class))
j = K0.new
p j.orig0(:known)
class K
  def known = 1
  alias orig respond_to?
  alias copy dup
  alias_method :same, :equal?
  alias_method :kind, :is_a?
  private def hidden = 2
end
class Sub < K
end
xs = [K.new, Sub.new, [], "s", nil]
xs.each do |k|
  p((k.orig(:known, true) rescue $!.class))
  p((k.orig(:hidden, true) rescue $!.class))
  p((k.copy.class rescue $!.class))
  p((k.same(k) rescue $!.class))
  p((k.kind(K) rescue $!.class))
end
j = Sub.new
p j.orig(:hidden, false), j.copy.class, j.same(j), j.kind(Sub)
