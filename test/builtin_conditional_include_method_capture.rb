# A method a conditional include brings into a builtin class, captured with
# method, public_method or instance_method: the module's method where the
# include ran, CRuby's NameError at the capture where it did not.

module Sh
  def shout(x = "!") = upcase + x
  private def hush = downcase
end
module Tw
  def twice = self * 2
end
module Ar
  def second = self[1]
end

def on?(n) = n > 0

class String; include Sh if on?(1); end
class Integer; include Tw if on?(0); end
class Array; include Ar if on?(1); end

p(("q".method(:shout).owner rescue $!.class))
p(("q".method(:shout).call("?") rescue $!.class))
p(("q".public_method(:shout).arity rescue $!.class))
p(("Q".public_method(:hush) rescue $!.class))
p(("Q".method(:hush).call rescue $!.class))
p((String.instance_method(:shout).owner rescue $!.class))
p(("q".method(:shout).unbind.owner rescue $!.class))
p(([7, 8].method(:second).call rescue $!.class))
p(([7, 8].method(:second).unbind.bind([1, 2]).call rescue $!.class))
p((3.method(:twice).call rescue $!.class))
p((3.method(:twice).owner rescue $!.class))
p((3.method(:twice).unbind.bind(4).call rescue $!.class))
p((Integer.instance_method(:twice) rescue $!.class))
m = ("q".method(:shout) rescue nil)
p m.name, m.receiver
