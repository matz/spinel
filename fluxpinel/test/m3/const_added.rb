# Module#const_added fires on constant writes, const_set, autoload, and new
# class/module definitions (before inherited and the body), including hooks
# prepended onto Module (Zeitwerk::ConstAdded pattern).

$log = []

class Base
  def self.inherited(sub)
    $log << [:inherited, sub.name]
  end
end

module Outer
  def self.const_added(name)
    $log << [:outer_added, name, const_defined?(name, false), autoload?(name)]
    super
  end
end

Outer.const_set(:A, 1)
Outer::B = 2
Outer::C ||= 3
Outer::C ||= 4 # already truthy, does not write or fire
Outer::D, Outer::E = 5, 6
Outer.autoload(:A, "/tmp/ignored") # already defined, does not fire
Outer.autoload(:F, "/tmp/f1")
Outer.autoload(:F, "/tmp/f2")
Outer.module_eval("class Sub < Base; $log << [:body]; end")
Outer.module_eval("class Sub < Base; $log << [:reopen]; end") # reopen does not fire
Outer.module_eval("module Mod; end")
Outer.module_eval("module Mod; end") # reopen does not fire

p $log
p [Module.private_method_defined?(:const_added), Module.method_defined?(:const_added)]

# An explicit call with no hook reaches the builtin, which is private.
module Bare
  def self.go = const_added(:x)
end
p Bare.go, Bare.send(:const_added, :y)
[-> { Bare.const_added(:z) }, -> { Bare.public_send(:const_added, :z) }].each do |c|
  c.call
rescue NoMethodError => e
  p e.message
end
module Asked
  def self.method_missing(name, *args) = p([:missing, name, args])
end
Asked.const_added(:q)
module Aliased
  class << self
    alias_method :plain_const_added, :const_added

    def const_added(name)
      p [:aliased, name]
      plain_const_added(name)
    end
  end
  Y = 1
end

# Module.prepend hook (Zeitwerk::ConstAdded pattern) with super chaining
$prep_log = []
module GlobalConstHook
  def const_added(cname)
    $prep_log << [self == Object ? :Object : name, cname] if self == Object || name == "Hooked" || name == "Outer"
    super
  end

  Module.prepend(self)
end

module Hooked
  X = 10
  class Inner; end
end

Outer::G = 7
p $prep_log
p $log.last

# explicit calls run a hook on Module
def Hooked.go = const_added(:own)
$prep_log.clear
Hooked.go
Hooked.send(:const_added, :sent)
Hooked.__send__(:const_added, :sent2)
Hooked.public_send(:const_added, :public)
Hooked.const_added(:direct)
Hooked.method(:const_added).call(:method)
p $prep_log

# An undefined const_added hides the prepended one: the constant is stored,
# and the write raises NoMethodError or calls method_missing.
def attempt
  yield
  p :ok
rescue => e
  p [e.class, e.message]
end

module Undefined
  def self.const_added(name) = p(name)
  class << self
    undef_method :const_added
  end
end
attempt { Undefined.const_set(:A, 1) }
attempt { Undefined::B = 2 }
attempt { Undefined::C ||= 3 }
attempt { Undefined::D, Undefined::E = 4, 5 }
attempt { Undefined.autoload(:F, "/tmp/ignored") }
attempt { module Undefined; class Inner; p :body; end; end }
attempt { Undefined::S = Struct.new(:a) }
attempt { Undefined::T = Data.define(:a) }
attempt { Undefined.send(:const_added, :x) }
p Undefined.constants.sort, Undefined.autoload?(:F)

module Extension
  undef_method :const_added rescue p $!.class
end
module Extended
  extend Extension
  class << self
    undef const_added
  end
end
attempt { Extended::A = 1 }

class Parent
  def self.const_added(name) = p([:parent, name])
end
class Child < Parent
  class << self
    undef const_added
  end
end
class Grandchild < Child; end
attempt { Grandchild::A = 1 }

module Missing
  def self.method_missing(name, *args) = p([:missing, name, args])
  class << self
    undef_method :const_added
  end
end
attempt { Missing::A = 1 }

# visibility does not matter to the hook, and its exception reaches the write
module Hidden
  class << self
    private

    def const_added(name) = raise("hidden #{name}")
  end
end
attempt { Hidden::A = 1 }
attempt { module Hidden; module Inner; p :body; end; end }
p Hidden::A, Hidden.const_defined?(:Inner)

# the value of a write outlives a hook that removes the constant
module Removing
  def self.const_added(name)
    remove_const(name)
    GC.start
  end
end
x = (Removing::A = "a" * 40)
y = Removing.const_set(:B, "b" * 40)
z = (Removing::C ||= "c" * 40)
p x, y, z, Removing.constants

# the targets of a multiple assignment take the elements the array had,
# though a hook changes it
module Changing
  @change = nil
  def self.change(&blk) = @change = blk
  def self.const_added(name) = @change&.call
end

values = [1, 2, 3]
Changing.change { values.clear }
result = (Changing::A, local, Changing::B = values)
p Changing::A, local, Changing::B, values, result.equal?(values)

values = [1, 2, 3, 4]
Changing::C, *Changing::D, Changing::E = values
p Changing::C, Changing::D, Changing::E

# a nested array is read when its turn comes
inner = [2, 3]
values = [1, inner, 4]
Changing.change { inner.clear; values.clear }
Changing::F, (Changing::G, Changing::H), Changing::I = values
p Changing::F, Changing::G, Changing::H, Changing::I

inner = [2, 3]
Changing.change { inner.map! { :changed } }
Changing::J, (Changing::K, second) = 1, inner
p Changing::J, Changing::K, second

values = [1, 2]
holder = Object.new
holder.define_singleton_method(:to_ary) { values }
Changing.change { values.clear }
Changing::L, Changing::M = holder
p Changing::L, Changing::M

# a hook that a reopened Module defines, called explicitly
class Module
  def const_added(name) = p([:reopened, name])
end
module Late
  def self.go = const_added(:own)
end
Late.go
Late.send(:const_added, :sent)
Late.const_added(:direct)

# Module itself without the hook (last: it stays undefined)
class Module
  undef_method :const_added
end
module Plain; end rescue p $!.class
