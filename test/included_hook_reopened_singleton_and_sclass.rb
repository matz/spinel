# Mixin hook splice edge cases:
# - singleton helper from a reopened module body and from an extended module
# - `class << self` (private) hook with `base.extend` and `base.class_eval`
# - `class << M` singleton-class hook
# - `base == Klass` / `base != Klass` / `base.is_a?(Class)` comparisons kept with receiver

module ReopenedMod
  def self.included(base)
    record_reopened(base)
  end
end

module ReopenedMod
  def self.record_reopened(base)
    $reopened ||= []
    $reopened << base.name
  end
end

class HostReopened
  include ReopenedMod
end

module ExtHelper
  def record_ext(base)
    $ext_rec ||= []
    $ext_rec << base.name
  end
end

module ExtendedMod
  extend ExtHelper
  def self.included(base)
    record_ext(base)
  end
end

class HostExtended
  include ExtendedMod
end

module SclassPlug
  module ClassMethods
    def plug_tag = "plug:#{name}"
  end

  class << self
    private

    def included(base)
      base.extend(ClassMethods)
      base.class_eval do
        def plug_inst = "inst"
      end
    end
  end
end

class HostPlug
  include SclassPlug
end

module TopApi
  def top_hi = "top:#{name}"
end

module TopSclassMod
end

class << TopSclassMod
  def included(base)
    base.extend(TopApi)
  end
end

class HostTopSclass
  include TopSclassMod
end

module CmpHook
  def self.included(base)
    $cmp ||= []
    $cmp << [base == HostCmpA, base != HostCmpA, base.is_a?(Class)]
  end
end

class HostCmpA
  include CmpHook
end

class HostCmpB
  include CmpHook
end

module ParentHook
  def included(base)
    $super_log ||= []
    $super_log << "parent:#{base.name}"
  end
end

module ChildSuperMod
  extend ParentHook
  class << self
    def included(base)
      $super_log ||= []
      $super_log << "child:#{base.name}"
      super
    end
  end
end

class HostSuper
  include ChildSuperMod
end

module LateParentHook
  def included(base)
    $late_super ||= []
    $late_super << "late:#{base.name}"
  end
end

module LateSuperMod
  class << self
    def included(base)
      $late_super ||= []
      $late_super << "before:#{base.name}"
      super
    end
  end
end

class HostLateBefore
  include LateSuperMod
end

LateSuperMod.extend(LateParentHook)

class HostLateAfter
  include LateSuperMod
end

p $reopened
p $ext_rec
p HostPlug.plug_tag
p HostPlug.new.plug_inst
p SclassPlug.respond_to?(:included)
p SclassPlug.respond_to?(:included, true)
p HostTopSclass.top_hi
p $cmp
p $super_log
p $late_super
