# Whole-program cplan_class_copy_unsure summary alongside module dsm_memo and
# view_push Class narrowing must latch settled analysis types in cplan_seal().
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
