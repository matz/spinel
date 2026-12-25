# A class with a builtin superclass (RuntimeError, Array, String) also
# finds methods that the program adds to that superclass's ancestors
# (Exception, StandardError) or to the builtin itself when it reopens them,
# and the included-hook guard also sees a module prepended to Enumerable.

module Impl
  def zork = "impl"
end

module MixZ
  def self.included(k)
    k.include Impl unless k.method_defined?(:zork)
  end
end

module H
  def zork = "h"
end

class Exception; include H; end
class E1 < RuntimeError; include MixZ; end
puts E1.new.zork

module Enumerable; prepend H; end
class Z1 < Array; include MixZ; end
puts Z1.new.zork

class String; prepend H; end
class K1 < String; include MixZ; end
puts K1.new("a").zork

class Exception; def yap = 1; end
class E2 < RuntimeError; end
p E2.method_defined?(:yap), E2.new.yap, E2.public_method_defined?(:yap)

module G; def gork = "g"; end
module Enumerable; include G; end
class Z2 < Array; end
p Z2.new.gork

class StandardError; def sork = 3; end
class E3 < RuntimeError; end
class F3 < E3; end
p F3.method_defined?(:sork), F3.new.sork
x = [E3, F3].first
p x.method_defined?(:sork)

class Exception; private def pork = 1; end
class E4 < RuntimeError; end
p E4.method_defined?(:pork), E4.private_method_defined?(:pork)

class String; def sork2 = 6; end
class S1 < String; end
p S1.method_defined?(:sork2), S1.new("a").sork2

# A method added to Enumerable keeps self as the receiver's own class.
module Enumerable; def cnt = count; end
class Z3 < Array; end
p Z3.new([1, 2]).cnt
class Q3 < Hash; end
q = Q3.new
q[:a] = 1
p q.cnt
