# Top-level and foreign mixin hooks fire on the elaboration walk (#10789):
# bare top-level include/extend pass Object/main in right-to-left argument
# order (including repeats and conditionals), and explicit-receiver mixins
# (multi-arg, inside another body, prepend, class_eval text, class << base,
# or with a target-shadowed module name) splice their hook bodies into a
# rooted reopening of the target class/module.
module A
  def self.included(base) = puts("A inc #{base}")
  def self.extended(base) = puts("A ext #{base} #{base.class}")
  def from_a = "a"
end

module B
  def self.included(base) = puts("B inc #{base}")
  def self.extended(base) = puts("B ext #{base} #{base.class}")
  def from_b = "b"
end

include A, B
include A
extend A, B
extend A
puts "#{from_a}-#{from_b}"

cond = ARGV.length == 99
include A if cond
extend A if cond
include B if !cond
extend B if !cond

module TopHookEval
  def self.included(base)
    base.class_eval do
      def top_hooked = "top_hooked"
    end
  end
end
include TopHookEval
puts Object.new.top_hooked

module ApiA
  def api_a = "aa"
end
module ApiB
  def api_b = "ab"
end
module ExtA
  def self.extended(base)
    puts "ExtA:#{base}"
    base.extend(ApiA)
  end
end
module ExtB
  def self.extended(base)
    puts "ExtB:#{base}"
    base.extend(ApiB)
  end
end
module MultiTarget; end
MultiTarget.extend(ExtA, ExtB)
puts "#{MultiTarget.api_a}-#{MultiTarget.api_b}"

module InHostTarget; end
class Host
  InHostTarget.extend(ExtA)
end
puts InHostTarget.api_a

module Extra
  def tag = "prepended_cm"
end
module Wrap
  def self.prepended(base)
    puts "prep #{base}"
    base.extend(Extra)
  end
  def speak = "[#{super}]"
end
class Box
  def speak = "hi"
end
Box.prepend(Wrap)
puts Box.tag
puts Box.new.speak

module Gen
  def self.included(base)
    base.class_eval "def generated = 42"
    class << base
      def added_cm = 99
    end
  end
end
class GenTarget; end
GenTarget.include(Gen)
puts "#{GenTarget.new.generated}-#{GenTarget.added_cm}"

module ShadowMod
  def self.tag = "root_shadow"
  def self.extended(base)
    puts self.tag
    base.extend(ApiA)
  end
end
module ShadowTarget
  module ShadowMod
    def self.tag = "nested_shadow"
  end
end
ShadowTarget.extend(ShadowMod)
puts ShadowTarget.api_a
