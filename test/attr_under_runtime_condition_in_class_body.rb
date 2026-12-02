# An attr_reader, attr_writer, attr_accessor or attr under a condition only
# the run decides, a statement of a class or module body, makes its methods
# where the statement runs, as a def there does; one whose branch does not
# run makes none.
class Code
  attr_reader :code if ARGV.empty?
  def initialize = @code = 5
end
p Code.new.code

class Block
  if ARGV.empty?
    attr_reader :blk
  end
  def initialize = @blk = :blk
end
p Block.new.blk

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
end
class WithMixed
  include Mixed
end
o = WithMixed.new
o.m = 9
p o.m

class Skipped
  attr_reader :q if ARGV.size > 5
  attr_accessor :r unless ARGV.empty?
end
p((Skipped.new.q rescue $!.class))
p(begin; Skipped.new.r = 1; rescue NoMethodError => e; e.class; end)
