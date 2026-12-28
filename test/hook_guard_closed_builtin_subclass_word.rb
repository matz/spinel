# A class below the guarded class writes its own word or undef for the
# builtin's method. That word answers for its objects, ahead of the
# builtin's word above.
class String; private :upcase; end
class Array; private :first; end
module Impl
  def upcase = :impl
  def first = :impl
end
class Y < String
  include Impl if ARGV.size > 5
end
class Z < Y; public :upcase; end
p((Z.new("c").upcase rescue $!.class))
p Z.public_method_defined?(:upcase)
class P < Y; protected :upcase; def peek(o) = o.upcase; end
p((P.new("z").peek(P.new("b")) rescue $!.class))
class U < Y; undef_method :upcase; end
p U.public_method_defined?(:upcase), U.private_method_defined?(:upcase)
class A < Array
  include Impl if ARGV.size > 5
end
class W < A; public :first; end
p((W.new([7]).first rescue $!.class))
class Mid < String; private :upcase; end
class Y2 < Mid
  include Impl if ARGV.size > 5
end
class Z2 < Y2; public :upcase; end
p((Z2.new("d").upcase rescue $!.class))
