# Guard checks on Module.new resolution for class_methods-style block lowering.

module RootScope
  $root_called = false
  class Module
    def self.new
      $root_called = true
      ::Module.new
    end
  end

  module Helper
    def helpers(&blk)
      mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, ::Module.new)
      mod.module_eval(&blk)
    end
  end

  class Target
    extend Helper
    helpers do
      def hi = :root_hi
    end
  end
end

module ReopenScope
  $reopen_called = false
  class Module
    def self.new
      $reopen_called = true
      ::Module.new
    end
  end

  module Helper
    def helpers(&blk)
      mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
      mod.module_eval(&blk)
    end
  end

  class Target
    module Helpers
      def existing = :old
    end
    extend Helper
    helpers do
      def added = :new
    end
  end
end

module LateScope
  $late_called = false
  module Helper
    def helpers(&blk)
      mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
      mod.module_eval(&blk)
    end
  end

  class Target
    extend Helper
    helpers do
      def early = :early
    end
  end

  class Module
    def self.new
      $late_called = true
      ::Module.new
    end
  end
end

module ExternalHelper
  def helpers(&blk)
    mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
    mod.module_eval(&blk)
  end
end

class ::Module
  def cmod_guard_tag = :module_tag
end

class UnrelatedFactory
  def new = :unrelated_new
  def initialize = nil
end

class TargetWithOwnModule
  $target_mod_called = false
  class Module
    def self.new
      $target_mod_called = true
      ::Module.new
    end
  end

  extend ExternalHelper
  helpers do
    def ping = :pong
  end
end

module AliasScope
  Module = ::Module

  module Helper
    def helpers(&blk)
      mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
      mod.module_eval(&blk)
    end
  end

  class Target
    extend Helper
    helpers do
      def via_alias = :alias_ok
    end
  end
end

module ChainedAliasScope
  M1 = ::Module
  Module = M1

  module Helper
    def helpers(&blk)
      mod = const_defined?(:Helpers, false) ? const_get(:Helpers) : const_set(:Helpers, Module.new)
      mod.module_eval(&blk)
    end
  end

  class Target
    extend Helper
    helpers do
      def via_chain = :chain_ok
    end
  end
end

p [$root_called, RootScope::Target::Helpers.instance_methods]
p [$reopen_called, ReopenScope::Target::Helpers.instance_methods.sort]
p [$late_called, LateScope::Target::Helpers.instance_methods]
p [$target_mod_called, TargetWithOwnModule::Helpers.cmod_guard_tag, TargetWithOwnModule::Helpers.instance_methods]
p [AliasScope::Target::Helpers.instance_methods, ChainedAliasScope::Target::Helpers.instance_methods]
p UnrelatedFactory.new.new
