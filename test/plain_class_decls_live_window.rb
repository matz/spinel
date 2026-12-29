# Verify lr_plain_decl covers def self.*, class << self, and surely-defined
# program module includes without advancing past raising/hooking declarations.

module PlainHelper
  def helper_tag = :ok
end

module OuterNs
  module NestedHelper
    def nested_tag = :nested
  end
end

class PlainDeclTarget
  include PlainHelper
  include OuterNs::NestedHelper

  def self.make
    new
  end

  class << self
    attr_reader :label
    def build
      new
    end
  end

  def initialize
    @v = 42
  end

  def v = @v
end

# Conditional module: include may raise NameError, so later defs must not be
# assumed defined before the include completes.
if ARGV.size > 99
  module CondMod
    def cm = 1
  end
end

begin
  class CondIncluder
    include CondMod
    def after_include = :reached
  end
rescue NameError => e
  puts "cond_mod: #{e.class}"
end

begin
  p CondIncluder.new.after_include
rescue NoMethodError => e
  puts "cond_mod_after: #{e.class}"
end

# Module with an included hook that instantiates the class before initialize
# is defined: the early instance must not assume @x was set by initialize.
$hook_early = nil
module HookedMod
  def self.included(base)
    $hook_early = base.new
  end
end

class HookedTarget
  include HookedMod
  def initialize
    @x = 77
  end
  def x = @x
end

# Included module defines initialize without setting @x; an early instance
# created before the class's own initialize runs the module's initialize.
module ModInit
  def initialize; end
end

class ModInitTarget
  include ModInit
  $mod_init_early = new
  def initialize
    @x = 88
  end
  def x = @x
end

# Module alias constant: `include AliasHelper` is a plain declaration when
# AliasHelper unconditionally aliases PlainHelper.
AliasHelper = PlainHelper

class AliasIncluder
  include AliasHelper
  def initialize
    @a = 55
  end
  def a = @a
end

p [PlainDeclTarget.make.v, PlainDeclTarget.build.v, PlainDeclTarget.new.helper_tag,
   PlainDeclTarget.new.nested_tag, PlainDeclTarget.label]
p [$hook_early.x, HookedTarget.new.x]
p [$mod_init_early.x, ModInitTarget.new.x]
p [AliasIncluder.new.a, AliasIncluder.new.helper_tag]

# Struct.new / Data.define subclasses with included initialize or early new
# must fail closed when elab_chain_versions returns -1 (tested with String ivar
# to exercise cplan_new_initializers independently of Struct scalar ivars).
class StructModInitTarget < Struct.new(:a)
  include ModInit
  $struct_mod_early = new
  def initialize
    @x = "s42"
  end
  def x = @x
end

module ModDataInit
  def initialize(**kw); super; end
end
class DataModInitTarget < Data.define(:a)
  include ModDataInit
  $data_mod_early = new(a: 1)
  def initialize(**kw)
    @x = "d43"
    super
  end
  def x = @x
end

class StructCondInitTarget < Struct.new(:a)
  include ModInit
  if ARGV.size > 99
    def initialize
      @x = "s44"
    end
  end
  def x = @x
end

module ModGoodInit
  def initialize
    @x = "s45"
  end
  def x = @x
end
class StructTwoModTarget < Struct.new(:a)
  include ModInit
  $struct_twomod_early = new
  include ModGoodInit
end

class StructEarlyMakeTarget < Struct.new(:a)
  def self.make = new
  $struct_make_early = make
  def initialize
    @x = "s46"
  end
  def x = @x
end

p [$struct_mod_early.x, StructModInitTarget.new.x]
p [$data_mod_early.x, DataModInitTarget.new(a: 2).x]
p StructCondInitTarget.new.x
p [$struct_twomod_early.x, StructTwoModTarget.new.x]
p [$struct_make_early.x, StructEarlyMakeTarget.new.x]
