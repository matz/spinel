# Edge cases for constant guards in class and module bodies:
# compound and multi-assign writes, conditional/failing/returning requires,
# rooted module definitions, rooted qualified reads, and safe-navigation !.

# 1. Non-plain writes must disqualify folding to the earlier plain write.
FLAG_OR = false
FLAG_OR ||= true
class OrWrite
  if FLAG_OR
    def m = :yes
  else
    def m = :no
  end
end
p OrWrite.new.m

FLAG_AND = true
FLAG_AND &&= false
class AndWrite
  if FLAG_AND
    def m = :yes
  else
    def m = :no
  end
end
p AndWrite.new.m

FLAG_M = false
FLAG_M, _unused = true, 1
class MasgnWrite
  if FLAG_M
    def m = :yes
  else
    def m = :no
  end
end
p MasgnWrite.new.m

# 2. Loaded-file assignments: skipped, rescued-raise, and early-return must not
# fold; an unconditional require whose assignment runs must still fold.
if ENV["SPINEL_NO_SUCH_ENV_VAR_XYZ"]
  require_relative "class_body_guard_constant_edge/flag_skip"
end
begin
  class SkipLoad
    if FLAG_SKIP
      def m = 1
    end
  end
rescue NameError => e
  puts "skip:#{e.class}"
end
p SkipLoad.instance_methods(false)

begin
  require_relative "class_body_guard_constant_edge/flag_raise"
rescue RuntimeError
end
begin
  class RaiseLoad
    if FLAG_RAISE
      def m = 1
    end
  end
rescue NameError => e
  puts "raise:#{e.class}"
end
p RaiseLoad.instance_methods(false)

require_relative "class_body_guard_constant_edge/flag_ret"
begin
  class RetLoad
    if FLAG_RET
      def m = 1
    end
  end
rescue NameError => e
  puts "ret:#{e.class}"
end
p RetLoad.instance_methods(false)

require_relative "class_body_guard_constant_edge/flag_ok"
class OkLoad
  if FLAG_OK
    def m = :loaded
  else
    def m = :nope
  end
end
p OkLoad.new.m

# 3. Rooted module inside another module defines ::RootedMod, not Wrap::RootedMod.
module Wrap
  module ::RootedMod
    RX = true
  end
end
begin
  module Wrap
    module RootedMod
      if RX
        def m = 1
      end
    end
  end
rescue NameError => e
  puts "rooted:#{e.class}"
end
p Wrap::RootedMod.instance_methods(false)

# 4. Rooted qualified read still matches top-level owner when shadowed.
module ShadowCfg
  SFLAG = true
end
module Outer
  module ShadowCfg; end
  class C
    if ::ShadowCfg::SFLAG
      def m = :rooted
    end
  end
end
p Outer::C.new.m

# 5. Safe-navigation ! on nil returns nil, not true.
NIL_FLAG = nil
class SafeNot
  if NIL_FLAG&.!
    def m = :yes
  else
    def m = :no
  end
end
p SafeNot.new.m

# 6. A write counts for the constant that the guard finds: one of the same last name in another scope does not.
module Cfg
  X = true
end
module Elsewhere
  module Cfg; end
  class Deeper
    class Cfg; end
  end
end
module Another
  Cfg = 1
end
class QualifiedRead
  if Cfg::X
    def self.s = 1
  end
end
p QualifiedRead.respond_to?(:s)

TOP = true
module Elsewhere
  TOP ||= 1
  Cfg::X ||= false
end
module Another
  TOP, _other = false, 1
end
class BareRead
  if TOP
    def self.s = 1
  end
end
p BareRead.respond_to?(:s)

# neither do one after the guard and one that keeps the truth of the value
LATER = true
LATER ||= false
class BeforeWrite
  if LATER
    def self.s = 1
  end
end
LATER &&= false
p BeforeWrite.respond_to?(:s), LATER

COUNT = 1
COUNT += 1
class Counted
  if COUNT
    def self.s = COUNT
  end
end
p Counted.s

# one through Object or a rooted path is to the top-level constant
VIA_OBJECT = true
Object::VIA_OBJECT &&= false
VIA_ROOT = true
module Elsewhere
  ::VIA_ROOT &&= false
end
class Rewritten
  if VIA_OBJECT
    def m = :yes
  else
    def m = :no
  end
  if VIA_ROOT
    def n = :yes
  else
    def n = :no
  end
end
p Rewritten.new.m, Rewritten.new.n

# and one in an ancestor hides the top-level one
HIDDEN = true
module Hides
  HIDDEN, _more = false, 1
end
class Inherits
  include Hides
  if HIDDEN
    def m = :yes
  else
    def m = :no
  end
end
p Inherits.new.m

# a namesake of an ancestor, and a superclass that a call makes, bring none
module Hides
  module Helpers
    HIDDEN, _again = false, 1
  end
end
module Plain
  module Helpers; end
end
class WithPlain
  include Plain::Helpers
  if HIDDEN
    def self.s = 1
  end
end
class FromStruct < Struct.new(:a)
  if HIDDEN
    def self.s = 1
  end
end
p WithPlain.respond_to?(:s), FromStruct.respond_to?(:s)

# Under a nested module named Object, `Object::Cfg` is not the top-level Cfg.
module ObjCfg; ON = true; end
module HoldsObject
  module Object
    module ObjCfg; ON, OTHER = false, 1; end
  end
  class Lexical
    if Object::ObjCfg::ON
      def m = :yes
    else
      def m = :no
    end
  end
end
p HoldsObject::Lexical.new.m
