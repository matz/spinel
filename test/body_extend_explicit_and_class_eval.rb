# Method-body `K.extend(M)` and `K.class_eval`/`module_eval`/`class_exec`/`module_exec { extend M }` via Step 7 link cells (#10866).
module ExtA
  def greet
    "from ExtA"
  end

  def which
    :a
  end

  def chained
    "ExtA->" + super
  end
end

module ExtB
  def greet
    "from ExtB"
  end

  def extra
    42
  end
end

class ExplicitTarget
end

class EvalTarget
end

class ModEvalTarget
end

class ClassExecTarget
end

class ModExecTarget
end

class MultiTarget
end

class FrozenTarget
end

class FrozenEvalTarget
end

class LateTarget
end

class PartialLateTarget
end

class WrapBeginTarget
end

class WrapRescueTarget
end

class WrapElseTarget
end

class WrapRescueModTarget
end

class WrapParenTarget
end

class WrapCaseTarget
end

class WrapCaseMatchTarget
end

class DeepEvalTarget
end

class DeepExplicitTarget
end

class DiscardedTailTarget
end

class NestedOuter
end

class NestedInner
end

class InstMethodTarget
end

class ParentBase
  def self.chained
    "ParentBase"
  end
end

class ChildWithOwn < ParentBase
  def self.greet
    "own greet"
  end
end

module OuterNS
  class ScopedTarget
  end

  class ScopedEvalTarget
  end
end

class OtherCaller
  def self.wire_other_eval
    ModEvalTarget.module_eval do
      extend ExtA
    end
    nil
  end

  def wire_from_instance
    InstMethodTarget.extend(ExtA)
    nil
  end
end

class ParenSelfTarget
  def self.wire_paren
    (extend ExtA)
    nil
  end
end

def wire_explicit
  ExplicitTarget.extend(ExtA)
  nil
end

def wire_eval
  EvalTarget.class_eval do
    extend ExtA
  end
  nil
end

def wire_class_exec
  $seen_arg = nil
  r = ClassExecTarget.class_exec(99) do |x|
    $seen_arg = x
    extend ExtA
    x + 1
  end
  [r, $seen_arg]
end

def wire_mod_exec
  ModExecTarget.module_exec do
    self.extend(ExtA)
  end
  nil
end

def wire_multi
  MultiTarget.extend(ExtA, ExtB)
  nil
end

def wire_frozen
  FrozenTarget.extend(ExtA)
  nil
end

def wire_frozen_eval
  FrozenEvalTarget.class_eval do
    extend ExtA
  end
  nil
end

def wire_late
  LateTarget.extend(LateExt)
  nil
end

def wire_partial_late
  PartialLateTarget.extend(ExtA, LateExt2)
  nil
end

def wire_wrap_begin
  WrapBeginTarget.class_eval do
    begin
      extend ExtA
    end
  end
  nil
end

def wire_wrap_rescue
  WrapRescueTarget.class_eval do
    begin
      raise "boom"
    rescue RuntimeError
      extend ExtA
    end
  end
  nil
end

def wire_wrap_else
  WrapElseTarget.class_eval do
    begin
      "ok"
    rescue RuntimeError
      nil
    else
      extend ExtA
    end
  end
  nil
end

def wire_wrap_rescue_mod
  WrapRescueModTarget.class_eval do
    raise("boom") rescue (extend ExtA)
  end
  nil
end

def wire_wrap_paren
  WrapParenTarget.class_eval do
    (extend ExtA)
  end
  nil
end

def wire_wrap_case(k)
  WrapCaseTarget.class_eval do
    case k
    when :go
      extend ExtA
    else
      nil
    end
  end
  nil
end

def wire_wrap_case_match(k)
  WrapCaseMatchTarget.class_eval do
    case k
    in :go
      extend ExtA
    else
      nil
    end
  end
  nil
end

def wire_deep_wrappers
  DeepEvalTarget.class_eval do
    ((((((((extend ExtA))))))))
  end
  ((((((((DeepExplicitTarget.extend(ExtA)))))))))
  nil
end

def wire_discarded_tail
  DiscardedTailTarget.class_eval do
    extend ExtA
  end
end

def wire_nested_eval
  NestedOuter.class_eval do
    NestedInner.class_eval do
      extend ExtA
    end
  end
  nil
end

def wire_paren_explicit
  (ChildWithOwn.extend(ExtA))
  nil
end

def wire_scoped
  OuterNS::ScopedTarget.extend(ExtA)
  OuterNS::ScopedEvalTarget.class_eval do
    extend ExtA
  end
  nil
end

puts ExplicitTarget.respond_to?(:greet)
puts ExplicitTarget.is_a?(ExtA)
puts (ExtA === ExplicitTarget)
begin
  ExplicitTarget.greet
  puts "unexpected"
rescue NoMethodError
  puts "before:NoMethodError"
end
wire_explicit
puts ExplicitTarget.respond_to?(:greet)
puts ExplicitTarget.greet
puts ExplicitTarget.is_a?(ExtA)
puts (ExtA === ExplicitTarget)

puts EvalTarget.respond_to?(:greet)
puts EvalTarget.is_a?(ExtA)
wire_eval
puts EvalTarget.respond_to?(:greet)
puts EvalTarget.greet
puts EvalTarget.is_a?(ExtA)

puts OtherCaller.respond_to?(:greet)
puts ModEvalTarget.respond_to?(:greet)
OtherCaller.wire_other_eval
puts OtherCaller.respond_to?(:greet)
puts ModEvalTarget.respond_to?(:greet)
puts ModEvalTarget.greet

puts InstMethodTarget.respond_to?(:greet)
OtherCaller.new.wire_from_instance
puts InstMethodTarget.respond_to?(:greet)
puts InstMethodTarget.greet

puts ClassExecTarget.respond_to?(:greet)
p wire_class_exec
puts ClassExecTarget.respond_to?(:greet)
puts ClassExecTarget.greet

puts ModExecTarget.respond_to?(:greet)
wire_mod_exec
puts ModExecTarget.respond_to?(:greet)
puts ModExecTarget.greet

puts MultiTarget.respond_to?(:greet)
puts MultiTarget.respond_to?(:extra)
wire_multi
puts MultiTarget.greet
puts MultiTarget.extra
puts MultiTarget.which

FrozenTarget.freeze
begin
  wire_frozen
  puts "no-raise"
rescue FrozenError
  puts "frozen-raised"
end
puts FrozenTarget.respond_to?(:greet)
puts FrozenTarget.is_a?(ExtA)

FrozenEvalTarget.freeze
begin
  wire_frozen_eval
  puts "no-raise"
rescue FrozenError
  puts "frozen-eval-raised"
end
puts FrozenEvalTarget.respond_to?(:greet)
puts FrozenEvalTarget.is_a?(ExtA)

begin
  wire_late
  puts "no-name-error"
rescue NameError
  puts "late-name-error"
end
puts LateTarget.respond_to?(:late_fn)

module LateExt
  def late_fn
    "from LateExt"
  end
end

wire_late
puts LateTarget.respond_to?(:late_fn)
puts LateTarget.late_fn

begin
  wire_partial_late
  puts "no-partial-name-error"
rescue NameError
  puts "partial-late-name-error"
end
puts PartialLateTarget.respond_to?(:greet)

module LateExt2
  def late2_fn
    "from LateExt2"
  end
end

wire_partial_late
puts PartialLateTarget.greet
puts PartialLateTarget.late2_fn

puts WrapBeginTarget.respond_to?(:greet)
wire_wrap_begin
puts WrapBeginTarget.greet

puts WrapRescueTarget.respond_to?(:greet)
wire_wrap_rescue
puts WrapRescueTarget.greet

puts WrapElseTarget.respond_to?(:greet)
wire_wrap_else
puts WrapElseTarget.greet

puts WrapRescueModTarget.respond_to?(:greet)
wire_wrap_rescue_mod
puts WrapRescueModTarget.greet

puts WrapParenTarget.respond_to?(:greet)
wire_wrap_paren
puts WrapParenTarget.greet

puts WrapCaseTarget.respond_to?(:greet)
wire_wrap_case(:go)
puts WrapCaseTarget.greet

puts WrapCaseMatchTarget.respond_to?(:greet)
wire_wrap_case_match(:go)
puts WrapCaseMatchTarget.greet

puts DeepEvalTarget.respond_to?(:greet)
puts DeepExplicitTarget.respond_to?(:greet)
wire_deep_wrappers
puts DeepEvalTarget.greet
puts DeepExplicitTarget.greet

puts DiscardedTailTarget.respond_to?(:greet)
wire_discarded_tail
puts DiscardedTailTarget.greet

puts NestedOuter.respond_to?(:greet)
puts NestedInner.respond_to?(:greet)
wire_nested_eval
puts NestedOuter.respond_to?(:greet)
puts NestedInner.respond_to?(:greet)
puts NestedInner.greet

puts ParenSelfTarget.respond_to?(:greet)
ParenSelfTarget.wire_paren
puts ParenSelfTarget.greet

puts ChildWithOwn.greet
puts ChildWithOwn.chained
wire_paren_explicit
puts ChildWithOwn.greet
puts ChildWithOwn.chained

puts OuterNS::ScopedTarget.respond_to?(:greet)
puts OuterNS::ScopedEvalTarget.respond_to?(:greet)
wire_scoped
puts OuterNS::ScopedTarget.greet
puts OuterNS::ScopedEvalTarget.greet
