# Module with an included hook that instantiates the class before initialize
# is defined: the early instance must not assume @x was set by initialize.
# Kept separate from plain_class_decls_live_window.rb because defining
# `included` conservatively disables plain-include scanning program-wide.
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

p [$hook_early.x, HookedTarget.new.x]
