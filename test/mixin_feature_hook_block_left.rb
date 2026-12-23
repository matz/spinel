# Kept blocks the record does not place are left as before: the module is mixed in.
# (What such a block defines is not asked here.)

module Concern
  def append_features(base)
    super
    base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
  end

  def included(base = nil, &block)
    if base.nil?
      @_included_block = block
    else
      super
    end
  end
end

# the block written twice: the second replaces the first
module Twice
  extend Concern
  included do
    define_method(:from_first) { :first }
  end
  included do
    define_method(:from_second) { :second }
  end
  def twice = :twice
end

# the block written under a condition
module Maybe
  extend Concern
  if ARGV.empty?
    included do
      define_method(:from_maybe) { :maybe }
    end
  end
  def maybe = :maybe
end

# the block writes an ivar, the class's: this one runs
module Keeps
  extend Concern
  included do
    @kept = [name]
  end
  def keeps = :keeps
end

class K
  include Twice
  include Maybe
  include Keeps
end

p K.include?(Twice), K.include?(Maybe), K.include?(Keeps)
p K.new.twice, K.new.maybe, K.new.keeps
p((K.new.from_first rescue :none))

# Registration call that reached an earlier definition before redefinition
module EarlyKeep
  def keep_early(&b) = b.call
end

module LateKeepConcern
  def append_features(base)
    super
    base.class_eval(&@late_keep_blk) if instance_variable_defined?(:@late_keep_blk)
  end

  def keep_early(&b)
    @late_keep_blk = b
  end
end

$early_keep_runs = 0
module RedefKeep
  extend EarlyKeep
  keep_early { $early_keep_runs += 1 }
  extend LateKeepConcern
end

class CRedefKeep
  include RedefKeep
end
p $early_keep_runs

# Registration call nested inside a short-circuited expression in an unconditional statement
$short_keep_ran = false
module ShortKeep
  extend Concern
  (ARGV.size > 0 && included { $short_keep_ran = true })
end

class CShortKeep
  include ShortKeep
end
p $short_keep_ran

# Argument-bearing eval/exec call must not drop argument evaluation
$exec_arg_ran = false
$exec_blk_ran = false
module ExecArgKeep
  def self.keep(&b); @exec_arg_blk = b; end
  keep { $exec_blk_ran = true }
  def self.append_features(base)
    super
    base.class_exec($exec_arg_ran = true, &@exec_arg_blk) if instance_variable_defined?(:@exec_arg_blk)
  end
end

class CExecArg
  include ExecArgKeep
end
p CExecArg.include?(ExecArgKeep), ($exec_arg_ran == $exec_blk_ran)

# Includer overrides class_eval: must not unwrap stored block directly
$custom_eval_ran = false
module CustomEvalMod
  def self.keep(&b); @custom_eval_blk = b; end
  keep { $custom_eval_ran = true }
  def self.append_features(base)
    super
    base.class_eval(&@custom_eval_blk) if instance_variable_defined?(:@custom_eval_blk)
  end
end

class CCustomEval
  def self.class_eval(&b); end
  include CustomEvalMod
end
p $custom_eval_ran

# Includer undefines class_eval: must not unwrap stored block directly
$undef_eval_ran = false
module UndefEvalMod
  def self.keep(&b); @undef_eval_blk = b; end
  keep { $undef_eval_ran = true }
  def self.append_features(base)
    super
    base.class_eval(&@undef_eval_blk) if instance_variable_defined?(:@undef_eval_blk)
  end
end

begin
  class CUndefEval
    class << self
      undef class_eval
    end
    include UndefEvalMod
  end
rescue NoMethodError
end
p $undef_eval_ran

# Embedded NUL in guard name must not fold to the true branch
$nul_guard_ran = false
module NulGuardMod
  def self.keep(&b); @nul_blk = b; end
  keep { $nul_guard_ran = true }
  def self.append_features(base)
    super
    base.class_eval(&@nul_blk) if instance_variable_defined?("@nul_blk\0bad")
  end
end

begin
  class CNulGuard
    include NulGuardMod
  end
rescue NameError
end
p $nul_guard_ran

# Multiple-assignment overwrite of stored ivar must decline splicing
$masgn_ran = false
module MasgnMod
  def self.keep(&b); @masgn_blk = b; end
  def self.clear; @masgn_blk, _ = nil, 0; end
  keep { $masgn_ran = true }
  clear
  def self.append_features(base)
    super
    base.class_eval(&@masgn_blk)
  end
end

begin
  class CMasgn
    include MasgnMod
  end
rescue ArgumentError
end
p $masgn_ran

# Method object invocation can overwrite stored ivar before include
$mobj_ran = false
module MethObjMod
  def self.keep(&b); @mobj_blk = b; end
  keep { $mobj_ran = true }
  MethObjMod.method(:keep).call
  def self.append_features(base)
    super
    base.class_eval(&@mobj_blk)
  end
end

begin
  class CMethObj
    include MethObjMod
  end
rescue ArgumentError
end
p $mobj_ran
