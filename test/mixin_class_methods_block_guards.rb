# Own-constant-table lookup and builtin override guards for class_methods-style
# block lowering.

module Builder
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.class_eval(&blk)
  end
end

module ModBuilder
  def class_methods(&blk)
    mod = const_defined?(:ClassMethods, false) ? const_get(:ClassMethods) : const_set(:ClassMethods, Module.new)
    mod.module_eval(&blk)
  end
end

# 1. Superclass constant Helpers = 42 does not block lowering on subclass WidgetSub.
class BaseInt
  Helpers = 42
end

class WidgetSub < BaseInt
  extend Builder
  helpers do
    def shout(s) = s.upcase
  end
  include Helpers
end

p BaseInt::Helpers, WidgetSub.new.shout("a"), WidgetSub::Helpers.instance_methods

# 2. Included module constant Helpers = 99 does not block lowering on WidgetMix.
module MixInt
  Helpers = 99
end

class WidgetMix
  include MixInt
  extend Builder
  helpers do
    def whisper(s) = s.downcase
  end
  include Helpers
end

p MixInt::Helpers, WidgetMix.new.whisper("A"), WidgetMix::Helpers.instance_methods

# 3. Superclass module Helpers is not reopened: WidgetOwnMod makes its own Helpers.
class BaseMod
  module Helpers
    def from_base = :base
  end
end

class WidgetOwnMod < BaseMod
  extend Builder
  helpers do
    def from_widget = :widget
  end
  include Helpers
end

p BaseMod::Helpers.instance_methods, WidgetOwnMod::Helpers.instance_methods, WidgetOwnMod.new.from_widget

# 4. Existing own module Helpers is reopened when all helper calls resolve to builtins.
class WidgetReopen
  module Helpers
    def first_m = :first
  end
  extend Builder
  helpers do
    def second_m = :second
  end
  include Helpers
end

p WidgetReopen::Helpers.instance_methods.sort, WidgetReopen.new.first_m, WidgetReopen.new.second_m

# 5. Overridden helper methods on the body class's singleton chain prevent lowering.
class EvalBox
  def initialize(tag) = @tag = tag
  def module_eval(&blk)
    puts "#{@tag}:eval:#{blk.call}"
  end
end

class DirectOverride
  extend ModBuilder
  def self.const_defined?(name, inherit = true)
    puts "direct:cd:#{name}:#{inherit}"
    true
  end
  def self.const_get(name)
    puts "direct:cg:#{name}"
    EvalBox.new("direct")
  end
  def self.const_set(name, val)
    puts "direct:cs:#{name}"
    val
  end
  class_methods do
    :direct_val
  end
end

module ExtOverrideMod
  def const_defined?(name, inherit = true)
    puts "ext:cd:#{name}:#{inherit}"
    true
  end
  def const_get(name)
    puts "ext:cg:#{name}"
    EvalBox.new("ext")
  end
  def const_set(name, val)
    puts "ext:cs:#{name}"
    val
  end
end

class ExtOverride
  extend ModBuilder
  extend ExtOverrideMod
  class_methods do
    :ext_val
  end
end

class SuperOverrideParent
  def self.const_defined?(name, inherit = true)
    puts "super:cd:#{name}:#{inherit}"
    true
  end
  def self.const_get(name)
    puts "super:cg:#{name}"
    EvalBox.new("super")
  end
  def self.const_set(name, val)
    puts "super:cs:#{name}"
    val
  end
end

class SuperOverride < SuperOverrideParent
  extend ModBuilder
  class_methods do
    :super_val
  end
end

# 6. Unrelated class defining those names does not block lowering on SiblingWidget.
class Unrelated
  def const_defined?(*) = false
  def const_get(*) = nil
  def const_set(*, _) = nil
  def module_eval(&) = nil
  def class_eval(&) = nil
end

class SiblingWidget
  extend ModBuilder
  class_methods do
    def ping = :pong
  end
  extend ClassMethods
end

p defined?(DirectOverride::ClassMethods), defined?(ExtOverride::ClassMethods), defined?(SuperOverride::ClassMethods)
p SiblingWidget.ping, SiblingWidget::ClassMethods.instance_methods
