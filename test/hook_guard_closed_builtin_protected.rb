# A builtin's method that the program makes protected, behind an include
# that may not run: a caller in another subclass of the builtin may call it,
# a call from outside may not.
class String; protected :upcase; end
module Impl; def upcase = :impl; end
class X < String; def peek(o) = o.upcase; end
class Y < String
  include Impl if ARGV.size > 5
  def own(o) = o.upcase
end
p X.new("a").peek(Y.new("b"))
p Y.new("a").own(Y.new("c"))
p Y.new("a").own(X.new("d"))
p((Y.new("e").upcase rescue $!.class))
