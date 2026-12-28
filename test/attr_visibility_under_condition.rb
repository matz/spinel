# A visibility word under a condition the run decides, on an attribute's
# method: the attribute answers with the visibility of the branch that ran,
# in its class, a subclass, a singleton class, a Struct's block, a module.
$w = ARGV.size + 2
class Base
  attr_reader :a, :b
  attr_accessor :c
  attr_writer :z
  def initialize = (@a, @b, @c = 1, 2, 3)
end
class Base
  private :a if $w == 3
  protected :b unless $w == 3
  ($w == 2) && private(:c=)
end
class Sub < Base
  def all(o) = [a, b, c, o.b, (self.c = 9), o.c]
end
s = Sub.new
p s.all(Sub.new), s.a, s.c
p((s.b rescue $!.message), ((s.c = 1) rescue $!.message))
s.z = 5
p s.instance_variable_get(:@z), Base.instance_method(:a).arity, Base.instance_methods(false).sort
p s.respond_to?(:a), s.respond_to?(:b), s.respond_to?(:c=), s.public_send(:a)
class C2
  class << self
    attr_accessor :conf
    private :conf if $w == 3
    private :conf= if $w == 2
  end
  self.conf = 4
end
p C2.conf, ((C2.conf = 1) rescue $!.message)
S = Struct.new(:q) do
  attr_reader :r
  private :r if $w == 2
end
p((S.new(1).r rescue $!.message))
module M
  attr_reader :mm
  private :mm if $w == 2
end
class UseM; include M; def g = mm.inspect; end
p UseM.new.g, (UseM.new.mm rescue $!.message)
a = Base.new
[a, s].each { |o| p o.a }
a.freeze
p(((a.z = 1) rescue $!.class))
class V
  attr_reader :e
  private :e if $w == 2
  public :e if $w == 1
end
class U
  attr_reader :e
  private :e if $w == 2
  public :e if $w == 2
end
p V.public_method_defined?(:e), V.private_method_defined?(:e), U.new.e
x = class W
  private :k if $w == 3
  attr_accessor :k
end
p x
