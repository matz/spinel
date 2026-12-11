# Runtime-celled *_method_defined? guards: bare, self., and explicit constant
# receivers querying methods defined/changed dynamically in method bodies.

class DynBareYes
  def self.add; define_method(:m) { :dyn }; end
end
DynBareYes.add if ARGV.size < 100
class DynBareYes
  unless method_defined?(:m)
    def m; :fallback; end
  end
end

class DynBareNo
  def self.add; define_method(:m) { :dyn }; end
end
DynBareNo.add if ARGV.size > 100
class DynBareNo
  unless method_defined?(:m)
    def m; :fallback; end
  end
end

class DynConstYes
  def self.add; define_method(:m) { :dyn_c }; end
end
DynConstYes.add if ARGV.size < 100
class DynConstYes
  unless DynConstYes.method_defined?(:m)
    def m; :fallback_c; end
  end
end

class DynConstNo
  def self.add; define_method(:m) { :dyn_c }; end
end
DynConstNo.add if ARGV.size > 100
class DynConstNo
  unless DynConstNo.method_defined?(:m)
    def m; :fallback_c; end
  end
end

class DynSelfNo
  def self.add; define_method(:m) { :dyn_s }; end
end
DynSelfNo.add if ARGV.size > 100
class DynSelfNo
  unless self.method_defined?(:m)
    def m; :fallback_s; end
  end
end

# Lone def under a runtime-celled guard: respond_to? must read its version cell
class LoneYes
  def self.add; define_method(:trig) { :on }; end
end
LoneYes.add if ARGV.size < 100
class LoneYes
  unless method_defined?(:trig)
    def helper; :only_when_no_trig; end
  end
end

class LoneNo
  def self.add; define_method(:trig) { :on }; end
end
LoneNo.add if ARGV.size > 100
class LoneNo
  unless method_defined?(:trig)
    def helper; :only_when_no_trig; end
  end
end

# Body visibility change queried by private_method_defined?
class VisHideYes
  def m; :v; end
  def self.hide; private :m; end
end
VisHideYes.hide if ARGV.size < 100
class VisHideYes
  if private_method_defined?(:m)
    def state; :hidden; end
  else
    def state; :visible; end
  end
end

class VisHideNo
  def m; :v; end
  def self.hide; private :m; end
end
VisHideNo.hide if ARGV.size > 100
class VisHideNo
  if private_method_defined?(:m)
    def state; :hidden; end
  else
    def state; :visible; end
  end
end

# Subclass inherit=false guard with runtime body define_method
class InhBase
  def m; :base; end
end
class InhSubYes < InhBase
  def self.add; define_method(:m) { :sub_dyn }; end
end
InhSubYes.add if ARGV.size < 100
class InhSubYes
  unless method_defined?(:m, false)
    def m; :sub_fallback; end
  end
end

class InhSubNo < InhBase
  def self.add; define_method(:m) { :sub_dyn }; end
end
InhSubNo.add if ARGV.size > 100
class InhSubNo
  unless method_defined?(:m, nil)
    def m; :sub_fallback; end
  end
end

# Single-version uncalled ENTRY_NAMED queried only by respond_to?
class LoneUnique
  def self.add; define_method(:uniq_trig) { :on }; end
end
LoneUnique.add if ARGV.size < 100
class LoneUnique
  unless method_defined?(:uniq_trig)
    def only_ever_checked_by_respond_to; :never_called; end
  end
end

# Class-method method_defined? must stay scoped to self's class hierarchy
class CmethodChecker
  def self.check; method_defined?(:m); end
end

# Explicit constant receiver with inherit=false
class DynOwnConstYes
  def self.add; define_method(:m) { :own_const_dyn }; end
end
DynOwnConstYes.add if ARGV.size < 100
class DynOwnConstYes
  unless DynOwnConstYes.method_defined?(:m, false)
    def m; :own_const_fb; end
  end
end

# Reopened builtin with body define_method + guard
class String
  def self.add_pr7_dyn; define_method(:pr7_str_dyn) { :str_dyn }; end
end
String.add_pr7_dyn if ARGV.size < 100
class String
  unless method_defined?(:pr7_str_dyn)
    def pr7_str_dyn; :str_fb; end
  end
end

# Body include + guard
module DynMix
  def dyn_mix_m; :from_mix; end
end
class DynIncYes
  def self.attach; include DynMix; end
end
DynIncYes.attach if ARGV.size < 100
class DynIncYes
  unless method_defined?(:dyn_mix_m)
    def dyn_mix_m; :inc_fb; end
  end
end

# Dynamic class query on a class with 2+ versions of the queried method
class DynMultiVer
  def self.a; define_method(:mv_m) { :a }; nil; end
  def self.b; define_method(:mv_m) { :b }; nil; end
end

# Guarded override of private Kernel methods must keep private fallback visibility when guard is false
class GuardKernelPriv
  def self.add
    def trig; end
  end
  if method_defined?(:trig)
    def puts(x); x; end
    def String(x); x; end
  end
end
GuardKernelPriv.add if ARGV.size > 100

class GuardKernelPubExplicit
  public :puts
  def self.add
    def trig; end
  end
  if method_defined?(:trig)
    def puts(x); x; end
  end
end
GuardKernelPubExplicit.add if ARGV.size > 100
class GuardKernelPubSub < GuardKernelPubExplicit
end

class GuardKernelLatePub
  def self.add
    def trig; end
  end
  if method_defined?(:trig)
    def puts(x); x; end
  end
end
GuardKernelLatePub.add if ARGV.size > 100

p DynBareYes.new.m
p DynBareNo.new.m
p DynConstYes.new.m
p DynConstNo.new.m
p DynSelfNo.new.m
p LoneYes.new.respond_to?(:helper)
p LoneNo.new.respond_to?(:helper)
p LoneNo.new.helper
p VisHideYes.new.state
p VisHideNo.new.state
p InhSubYes.new.m
p InhSubNo.new.m
p LoneUnique.new.respond_to?(:only_ever_checked_by_respond_to)
p CmethodChecker.check
p DynOwnConstYes.new.m
p "x".pr7_str_dyn
p DynIncYes.new.dyn_mix_m
k = [DynBareYes, DynBareNo][ARGV.size]
p k.method_defined?(:m)
km = [DynMultiVer, DynBareNo][ARGV.size]
p km.method_defined?(:mv_m)
DynMultiVer.a
p km.method_defined?(:mv_m)
DynMultiVer.b
p km.method_defined?(:mv_m)
_unused_pub = -> { GuardKernelPriv.class_eval { public :puts } }
p [GuardKernelPriv.private_method_defined?(:puts), GuardKernelPriv.public_method_defined?(:puts), GuardKernelPriv.method_defined?(:puts)]
p [GuardKernelPriv.private_method_defined?(:String), GuardKernelPriv.public_method_defined?(:String), GuardKernelPriv.method_defined?(:String)]
p [GuardKernelPubExplicit.private_method_defined?(:puts), GuardKernelPubExplicit.public_method_defined?(:puts), GuardKernelPubExplicit.method_defined?(:puts)]
p [GuardKernelPubExplicit.method_defined?(:puts, false), GuardKernelPubExplicit.method_defined?(:puts, nil), GuardKernelPubExplicit.public_method_defined?(:puts, false)]
p [GuardKernelPubSub.method_defined?(:puts, false), GuardKernelPubSub.public_method_defined?(:puts)]
p [GuardKernelLatePub.public_method_defined?(:puts), GuardKernelLatePub.private_method_defined?(:puts), GuardKernelLatePub.method_defined?(:puts, false)]
class GuardKernelLatePub
  public :puts
end
p [GuardKernelLatePub.public_method_defined?(:puts), GuardKernelLatePub.private_method_defined?(:puts), GuardKernelLatePub.method_defined?(:puts, false)]

# Guard in rescue/retry body must not fold permanently to else arm
$retry_log = []
begin
  class String
    if method_defined?(:spin_retry_probe, false)
      $retry_log << :yes
    else
      def spin_retry_probe; 1; end
      $retry_log << :def
      raise "again"
    end
  end
rescue
  retry
end
p $retry_log

# Guard in loop with later mutator must not fold permanently
$loop_log = []
li = 0
while li < 2
  class String
    unless method_defined?(:spin_loop_probe, false)
      $loop_log << :missing
    end
  end
  class String
    def spin_loop_probe; 1; end
  end
  li += 1
end
p $loop_log

# Negated guard must not fold when a pending lambda reopens TrueClass#!
$bang_log = []
change_bang = -> { class TrueClass; def !; true; end; end }
class BangProbeBefore
  def m; end
  if !method_defined?(:m)
    $bang_log << :changed
  else
    $bang_log << :builtin
  end
end
change_bang.call
class BangProbeAfter
  def m; end
  if !method_defined?(:m)
    $bang_log << :changed
  else
    $bang_log << :builtin
  end
end
p $bang_log
