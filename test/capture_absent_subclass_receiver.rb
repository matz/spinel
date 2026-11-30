# A Method's maker of a method no version of which is made yet raises
# NameError, as in CRuby, also in a class that others inherit from: the
# message names the receiver's class, read at the run.
class K
  def self.setup = (def x = 1)
end
class S < K; end
p((K.new.method(:x) rescue $!.class))
p((K.new.method(:x).call rescue $!.class))
e = (K.new.method(:x) rescue $!)
p e.class, e.message, e.name
K.setup
p K.new.method(:x).call, S.new.method(:x).call, S.new.method(:x).owner

# A module's def behind a condition in its body that does not hold, beside
# a later module's def, in an includer others inherit from.
module Left; end
module Right; end
class Host
  include Right
  include Left
end
class Sub < Host; end
module Left; z = ARGV.size > 3 && (def chosen = 1); end
p((Host.new.method(:chosen) rescue $!.class))
p((Host.new.method(:chosen).call rescue $!.class))
p((Sub.new.method(:chosen) rescue $!.message))
module Right; def chosen = 2; end
p Host.new.method(:chosen).call, Sub.new.method(:chosen).owner
