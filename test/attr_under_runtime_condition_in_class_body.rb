# An attr_reader, attr_writer, attr_accessor or attr under a condition only
# the run decides, a statement of a class or module body, makes its methods
# where the statement runs, as CRuby's does; one whose branch does not run
# makes none. respond_to?, method_defined? and the method lists say so too,
# also where another class has an accessor of the same name.
class Code
  attr_reader :code if ARGV.empty?
  def initialize = @code = 5
end
p Code.new.code

class Block
  if ARGV.empty?
    attr_reader :a
  end
  def initialize = @a = :a
end
p Block.new.a

class Acc
  attr_accessor :x unless ARGV.size > 5
end
o = Acc.new
o.x = 3
p o.x

class WriterThenReader
  attr_writer :w if ARGV.empty?
  attr_reader :w
end
o = WriterThenReader.new
o.w = 4
p o.w

class Names
  attr_accessor :a, "b" if ARGV.empty?
end
o = Names.new
o.a = 1
o.b = 2
p [o.a, o.b]

class Arms
  if ARGV.size > 5
    attr_reader :z
  else
    attr_writer :z
  end
  def z = "#{@z}!"
end
o = Arms.new
o.z = 3
p o.z

class Old
  attr :t if ARGV.empty?
  def initialize = @t = "t"
end
p Old.new.t

module Mixed
  attr_accessor :m if ARGV.empty?
  attr_reader :n if ARGV.size > 5
end
class WithMixed
  include Mixed
end
o = WithMixed.new
o.m = 9
p o.m, o.respond_to?(:m), o.respond_to?(:n), WithMixed.method_defined?(:n)
p((o.n rescue $!.class))

class Skipped
  attr_reader :q if ARGV.size > 5
  attr_accessor :r unless ARGV.empty?
  def get = q
end
p((Skipped.new.q rescue $!.class))
p(begin; Skipped.new.r = 1; rescue NoMethodError => e; e.class; end)
p((Skipped.new.get rescue [$!.class, $!.message]))

class Yes
  attr_reader :code if ARGV.empty?
  attr_writer :y unless ARGV.size > 5
  def initialize = @code = 6
  def get = code
end
p Yes.new.get
p Yes.new.respond_to?(:code), Yes.method_defined?(:code), Yes.instance_methods(false).sort
p Yes.new.respond_to?(:y=), Yes.public_method_defined?(:y=)
p Skipped.new.respond_to?(:q), Skipped.method_defined?(:q), Skipped.instance_methods(false).sort

class Priv
  private
  attr_reader :pv if ARGV.empty?
  public
  def initialize = @pv = 1
  def get = pv
end
p Priv.new.get, Priv.new.respond_to?(:pv), Priv.private_method_defined?(:pv)
p((Priv.new.pv rescue $!.class))

class Sing
  class << self
    attr_accessor :conf if ARGV.empty?
  end
end
Sing.conf = 3
p Sing.conf, Sing.respond_to?(:conf)

class Base
  def code = :base
end
class Kid < Base
  attr_reader :code if ARGV.size > 5
end
p Kid.new.code

class Again
  attr_reader :v
  def initialize = @v = 7
end
class Again
  attr_reader :v if ARGV.empty?
end
p Again.new.v, Again.instance_method(:v).owner
