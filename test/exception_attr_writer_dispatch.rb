# An attribute writer of the program's exception class, called on a value
# whose class only the run knows: `$!`, a rescue of several classes, a
# raise of a class held in a variable.
class AppError < StandardError
  attr_accessor :code
  attr_writer :only
  def initialize(m = "dflt", code = 1)
    super(m)
    @code = code
  end
  def seen = @only
end
class Deep < AppError
  attr_accessor :depth
end
class Other < StandardError
  attr_accessor :code
end
class Plain
  attr_accessor :code
end

begin
  raise AppError
rescue AppError, IOError => e
  e.code = 8
  p e.code
  e.code += 2
  p e.code
  x = (e.code = 5)
  p x, e.code
  e.only = :o
  p e.seen
end

begin
  raise AppError
rescue => e
  $!.code = 9
  p e.code
  $!.code += 1
  p e.code
  $!.code ||= 4
  p e.code
  $!.code &&= "set"
  p e.code
  $!.code, y = 6, 7
  p e.code, y
end

# several classes with a writer of the name, a subclass and an object
# that is no exception
[AppError, Deep, Other].each do |k|
  begin
    raise k
  rescue => e
    e.code = k.name
    p e.code
  end
end
[Plain.new, AppError.new, Deep.new].each do |o|
  o.code = 3
  o.code += 1
  p o.code
end

# a class without the writer
[Other, IOError].each do |k|
  begin
    raise k
  rescue => e
    begin
      e.depth = 1
    rescue NoMethodError => n
      puts n.message
    end
  end
end
begin
  raise Deep
rescue AppError, IOError => e
  e.depth = [1]
  e.depth += [2]
  p e.depth, e.code
end

# a private writer, a writer the class defines, and a frozen receiver
class Guarded < StandardError
  attr_accessor :code
  attr_reader :level
  private attr_writer :secret
  def level=(v)
    @level = v * 2
  end
end
[Guarded, Other].each do |k|
  begin
    raise k
  rescue => e
    e&.code = 3
    p e.code
    e.public_send(:code=, 4)
    p e.code
    begin
      e.level = 5
      p e.level
    rescue NoMethodError => n
      puts n.message
    end
    begin
      e.secret = 5
    rescue NoMethodError => n
      puts n.class
    end
    e.freeze
    begin
      e.code = 1
    rescue FrozenError => n
      puts n.class
    end
    p e.code
  end
end

# a private section in a class body that does not run closes no method
class Bumped < StandardError
  def bump(v)
    v
  end
  attr_reader :mark
  def mark=(v)
    @mark = v
  end
end
if ARGV.size > 0
  class Bumped
    private
    def bump(v)
      -v
    end
    def mark=(v)
      @mark = -v
    end
  end
end
def caught(k)
  raise k
rescue Bumped, IOError => e
  e
end
p caught(Bumped).bump(7)
b = caught(Bumped)
b.mark = 8
p b.mark

# a writer called through its Method stores what the method makes of the argument
class Wraps < StandardError
  attr_reader :list, :map
  def list=(v)
    @list = [v]
  end
  def map=(v)
    @map = { v => 1 }
  end
end
begin
  raise Wraps
rescue StandardError => e
  e.method(:list=).call(6)
  p e.list
  m = e.method(:map=)
  m.call(7)
  p e.map
  p e.send(:list=, 8)
  e.method(:list=).unbind.bind(e).call(9)
  p e.list
  e.method(:list=).to_proc.call(10)
  p e.list
  p((e.list = 11))
  p e.list
end

# a class with a freeze of its own keeps its methods' stores
class Filled < StandardError
  def det = @det ||= "det"
  def freeze
    det
    super
  end
end
class Loose < StandardError
  def freeze = self
  def poke = (@poke = 3)
end
begin
  raise Filled
rescue Filled, IOError => e
  e.freeze
  p e.det
end
begin
  raise Loose
rescue Loose, IOError => e
  e.freeze
  p e.poke
end

# a write of a frozen value raises, whichever form it takes
class Stiff < StandardError
  attr_accessor :code
end
def refused
  yield
rescue FrozenError => n
  puts n.message
end
begin
  raise Stiff
rescue Stiff, IOError => e
  e.code = 1
  e.freeze
  refused { e.code = 2 }
  refused { e.code += 2 }
  refused { e.send(:code=, 2) }
  refused { e&.code = 2 }
  a = [e, 3]
  refused { a[0].code, x = 2, 3 }
  p e.code
end

# ... after the operand of an operator write has run
def bump
  puts "bump"
  2
end
begin
  raise Stiff
rescue Stiff, IOError => e
  e.code = 1
  e.freeze
  h = {held: e, other: 3}
  begin
    h[:held].code += bump
    puts "stored"
  rescue FrozenError => n
    puts n.message
  end
  begin
    h[:held].code &&= bump
    puts "stored"
  rescue FrozenError => n
    puts n.message
  end
  p h[:held].code
end
begin
  raise Stiff
rescue Stiff, IOError => e
  h = {held: e, other: 3}
  h[:held].code ||= bump
  h[:held].code += bump
  puts "stored"
  p e.code
end
