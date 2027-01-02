$__cond_def1 = 7

class A
  def original = 42
  alias pick original
  alias saved pick if ARGV.empty?
end

p $__cond_def1
p A.new.saved
