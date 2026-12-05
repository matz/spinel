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

# Spliced hook bodies preserve the hook module's lexical constant bindings
# (including inside `class << base` defs, foreign `Target.extend(Hook)` calls
# inside another class body, outer lexical modules, and shadowed top-level
# constants), while string `class_eval` text still resolves in the target.
module LexTokenMod
  TOKEN = 7
  def self.included(base)
    @last = base
    class << base
      def token
        TOKEN
      end
    end
  end
end
class LexTokenClass
  TOKEN = 9
  include LexTokenMod
end
puts LexTokenClass.token

module LexHook
  VALUE = "hook"
  def self.extended(base)
    base.class
    puts VALUE
  end
end
module LexTarget
  VALUE = "target"
end
class LexHost
  LexTarget.extend(LexHook)
end

module LexHookStruct
  VALUE = "hook_struct"
  def self.extended(base)
    base.extend(ApiA)
    puts VALUE
  end
end
module LexTargetStruct
  VALUE = "target_struct"
end
class LexHostStruct
  LexTargetStruct.extend(LexHookStruct)
end
puts LexTargetStruct.api_a

TOP_LEX_VAL = "top_val"
module OuterLex
  OUTER_VAL = "outer_val"
  module InnerHook
    def self.included(base)
      base.class_eval do
        def got_outer = OUTER_VAL
        def got_top = TOP_LEX_VAL
      end
      base.class_eval "def got_str_eval = OUTER_VAL"
    end
  end
end
class ShadowLexClass
  OUTER_VAL = "target_outer"
  TOP_LEX_VAL = "target_top"
  include OuterLex::InnerHook
end
s_lex = ShadowLexClass.new
puts "#{s_lex.got_outer}-#{s_lex.got_top}-#{s_lex.got_str_eval}"

# 1. Singleton-class constant on `class << K` takes precedence over Hook::TOKEN
module SgPrecedenceHook
  TOKEN = 7
  def self.included(base)
    class << base
      def token = TOKEN
    end
  end
end
class SgPrecedenceK
  class << self
    TOKEN = 9
  end
  include SgPrecedenceHook
end
puts SgPrecedenceK.token

# 2. Private constant in Hook remains accessible lexically in spliced hooks,
#    while an explicit external path still raises NameError
module PrivConstHook
  TOKEN = 7
  private_constant :TOKEN
  def self.extended(base)
    base.superclass
    puts TOKEN
  end
end
class PrivConstTarget; end
PrivConstTarget.extend(PrivConstHook)
begin
  p PrivConstHook::TOKEN
rescue NameError
  puts "priv_external_blocked"
end

# 3. Deferred lexical lookup sees a nearer constant added after the include
module LateNearerOuter
  TOKEN = 7
  module Hook
    def self.included(base)
      base.define_method(:token) { TOKEN }
    end
    class Target
      include Hook
    end
    TOKEN = 9
  end
end
puts LateNearerOuter::Hook::Target.new.token

# 4. Late-defined hook constant shadows top-level constant at call time
LATE_VAL = :top
module LateHookMod
  def self.extended(base)
    base.class_eval do
      def late_val = LATE_VAL
    end
  end
  class Target; end
  Target.extend(LateHookMod)
  LATE_VAL = :late
end
puts LateHookMod::Target.new.late_val

# 5. Singleton-local constant inside `class << base` takes precedence over Hook::TOKEN
module SgLocalHook
  TOKEN = 7
  def self.extended(base)
    class << base
      TOKEN = 9
      def token = TOKEN
    end
  end
end
class SgLocalTarget; end
SgLocalTarget.extend(SgLocalHook)
puts SgLocalTarget.token

# 6. Hook included into target's own `class << self` still reads Hook::TOKEN
module SgTargetOnlyHook
  TOKEN = 7
  def self.included(base)
    base.class_eval { def token = TOKEN }
  end
end
class SgTargetOnlyK
  class << self
    TOKEN = 9
    include SgTargetOnlyHook
  end
end
puts SgTargetOnlyK.token


