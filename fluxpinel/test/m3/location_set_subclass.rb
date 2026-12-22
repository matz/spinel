# Thread::Backtrace::Location is made only by the runtime; a Set subclass gets Set::SubclassCompatible
class SubLoc < Thread::Backtrace::Location; end
begin; SubLoc.new; rescue NoMethodError => e; p e.message; end
begin; Thread::Backtrace::Location.new; rescue NoMethodError => e; p e.message; end
begin; Thread::Backtrace::Location.allocate; rescue TypeError => e; p e.message; end
begin; SubLoc.allocate; rescue TypeError => e; p e.message; end
p caller_locations(0, 1).first.class

require "set"
class A < Set; end
class B < A; end
a = A.new([1, 2])
a << a
p a.inspect, A.new.to_s, B.new([3]).inspect
p Set.new([1]).inspect
s = Set.new
s << s
p s.inspect
class D < Set; def inspect = "D!"; end
p D.new.inspect, D.new([1]).to_s
class E < Set; def to_s = "E!"; end
p E.new.to_s, E.new([1]).inspect
p A.instance_method(:inspect).owner, A.new.method(:to_s).owner, Set.instance_method(:inspect).owner
p B.instance_method(:inspect).owner, A.ancestors.first(3), B.ancestors.first(4)
k = Class.new(Set)
p k.instance_method(:inspect).owner
p k.new([1]).inspect.sub(/0x\h+/, "X")
puts "#{A.new([5])}"

# private_constant keeps a constant from A::B, defined?(A::B) and constants,
# so the package's SubclassCompatible is not visible from outside Set
def t = p(yield) rescue p($!.class)
p Set.constants.include?(:SubclassCompatible), defined?(Set::SubclassCompatible)
t { Set::SubclassCompatible }

module M
  X = 1
  private_constant :X
  p X, defined?(X), defined?(self::X)
end

class C
  include M
  def x = X
end

p M.constants, C.new.x, defined?(M::X), defined?(C::X), M.const_get(:X), M.const_defined?(:X)
begin; M::X; rescue NameError => e; p e.message, e.name; end
t { C::X }
M.public_constant(:X)
p M::X, M.constants
t { M.private_constant(:Nope) }
Y = 2
Object.send(:private_constant, :Y)
p Y, defined?(::Y)
begin; ::Y; rescue NameError => e; p e.message; end

# in class << self the constant belongs to the singleton class
class S1
  class << self
    LIM = 5
    OTHER = 6
    private_constant :LIM, "OTHER"
    def lim = [LIM, OTHER]
  end
end
p S1.lim, S1.singleton_class.constants

# names and receivers of the errors, and a frozen module
def err = yield rescue p($!.class, $!.message, ($!.name if $!.is_a?(NameError)))
err { M.private_constant(5) }
err { M.private_constant(nil) }
o = Object.new
def o.to_str = "X"
M.private_constant(o)
err { M::X }
M.public_constant(o)
err { M.private_constant(:Nope) }
F = Module.new
F.const_set(:Z, 1)
F.freeze
err { F.send(:private_constant, :Z) }
p F::Z
module Inc; W = 1; private_constant :W; end
class K; include Inc; end
begin; K::W; rescue NameError => e; p e.message, e.name, e.receiver; end

# a require outside the autoload replaces the entry, and the constant is public;
# a read that runs the autoload keeps the constant private
require "tmpdir"
Dir.mktmpdir do |tmp|
  dir = File.realpath(tmp)
  File.write("#{dir}/au.rb", "module Al; Au = 1; end\n")
  File.write("#{dir}/bu.rb", "module Al; Bu = 2; end\n")
  module Al; end
  Al.autoload(:Au, "#{dir}/au.rb")
  Al.autoload(:Bu, "#{dir}/bu.rb")
  Al.send(:private_constant, :Au, :Bu)
  require "#{dir}/au.rb"
  p Al::Au, Al.constants
  p Al.const_get(:Bu), Al.constants
  err { Al::Bu }
end

# a second autoload call makes the entry public; a file that raises leaves the
# autoload; a file that changes the visibility during the autoload does not
Dir.mktmpdir do |tmp|
  dir = File.realpath(tmp)
  File.write("#{dir}/au.rb", "module Am; Au = 1; end\n")
  File.write("#{dir}/bad.rb", "module Am; Bad = 2; end\nraise 'boom'\n")
  File.write("#{dir}/pub.rb", "module Am; Pu = 3; public_constant :Pu; end\n")
  File.write("#{dir}/redef.rb", "module Am; Re = 4; remove_const :Re; Re = 5; end\n")
  module Am; end
  Am.autoload(:Au, "#{dir}/au.rb")
  Am.send(:private_constant, :Au)
  Am.autoload(:Au, "#{dir}/au.rb")
  p Am::Au, Am.constants
  Am.autoload(:Bad, "#{dir}/bad.rb")
  Am.send(:private_constant, :Bad)
  err { Am.const_get(:Bad) }
  err { Am.const_get(:Bad) }
  err { Am::Bad }
  p Am.constants.include?(:Bad), Am.autoload?(:Bad).nil?
  Am.autoload(:Pu, "#{dir}/pub.rb")
  Am.autoload(:Re, "#{dir}/redef.rb")
  Am.send(:private_constant, :Pu, :Re)
  p Am.const_get(:Pu), Am.const_get(:Re)
  err { Am::Pu }
  err { Am::Re }
end
