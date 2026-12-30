# Whole-program call-plan summaries (capt_collect / cplan_class_copy_unsure)
# must latch settled analysis types in cplan_seal() before any codegen
# view_push or ie_body_retype runs.

# 1. capt_collect inside emit_ie_poly object arm (ie_body_retype on self) before non-object arm
class CapA; end

x = ARGV.empty? ? 1 : CapA.new
begin
  x.instance_eval do
    (1.method(:other_missing_1) rescue nil)
    self.instance_eval { method(:no_such_m_1) }
  end
rescue NameError => e
  p [:cap_poly_ie, e.class, e.name, e.message.include?("Integer")]
end

# 2. capt_collect with polymorphic instance_eval across yielding call sites
def run_cap
  (1.method(:other_missing_2) rescue nil)
  v = yield
  v.instance_eval { method(:no_such_m_2) }
end

begin
  run_cap { CapA.new }
rescue NameError => e
  p [:cap_yield_a, e.class, e.name]
end

begin
  run_cap { 1 }
rescue NameError => e
  p [:cap_yield_int, e.class, e.name, e.message.include?("Integer")]
end

# 3. cplan_class_copy_unsure alongside module dsm_memo and view_push Class narrowing
module DsmMemoMod
  def counter
    n = 0
    define_singleton_method(:counter) { n += 1 }
    n
  end
end

class DsmBase
  extend DsmMemoMod
end

class DsmSub < DsmBase; end

y = ARGV.empty? ? "hi" : DsmBase
if y.is_a?(Class)
  p [y.dup.superclass.name, DsmBase.counter, DsmSub.counter]
else
  p [y.dup, DsmBase.counter, DsmSub.counter]
end
p [DsmBase.counter, DsmSub.counter]
