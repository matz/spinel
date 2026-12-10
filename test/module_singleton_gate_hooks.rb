# Module singleton gating preserves included/extended/prepended hooks,
# module-value calls, module_function, extend, and JSON.[] (direct & via value).
require "json"

LOG = []

module HookMod
  def self.included(base)
    LOG << "included:#{base}"
  end

  def self.extended(base)
    LOG << "extended:#{base}"
  end

  def self.[](x)
    x * 3
  end

  def helper
    :from_hook_mod
  end
end

module PrepMod
  def self.prepended(base)
    LOG << "prepended:#{base}"
  end

  def greet
    "prep:" + super
  end
end

module MfHelper
  def twice(n)
    n * 2
  end
  module_function :twice
end

class Host
  include HookMod
  include MfHelper
  prepend PrepMod

  def greet
    "host"
  end

  def run
    [helper, twice(6), greet]
  end
end

class ExtTarget
  extend HookMod
end

class Object
  def obj_self_for_mod_gate
    self
  end
end

module HostEscapeMod
  def self.escape
    obj_self_for_mod_gate
  end

  def self.secret
    :escaped_secret
  end
end

module AncMod
  def self.secret; :anc_secret; end
  def self.me; ancestors.first; end
end

class AncParent
  def self.me; ancestors.first; end
end

class AncChild < AncParent
  def self.secret; :child_anc_secret; end
end

module SuperAncMod
  def self.ancestors; super; end
  def self.secret; :mod_super_anc; end
end

class SupBase
  def self.secret; :base_secret; end
end

class SupSub < SupBase
  def self.my_parent; superclass; end
end

class SupSuperSub < SupBase
  def self.superclass; super; end
end

def call_secret_dyn(x)
  x.secret
end

p LOG
m = HookMod
p m[4]
p Host.new.run
p ExtTarget.helper
p MfHelper.twice(9)
p call_secret_dyn([HostEscapeMod.escape, "x"][ARGV.size])
p call_secret_dyn([AncMod.me, "x"][ARGV.size])
p call_secret_dyn([AncChild.me, "x"][ARGV.size])
p call_secret_dyn([SuperAncMod.ancestors.first, "x"][ARGV.size])
p call_secret_dyn([SupSub.my_parent, "x"][ARGV.size])
p call_secret_dyn([SupSuperSub.superclass, "x"][ARGV.size])
p JSON['{"x":1}']
j = JSON
p j['{"y":2}']
