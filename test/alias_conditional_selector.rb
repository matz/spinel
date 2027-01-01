$__cond_def1 = 99
class K
  def source = 10
  alias pick source
  def pick = 20 if ARGV.empty?
  alias saved pick
end
p K.new.pick, K.new.saved, $__cond_def1
p global_variables.include?(:$__cond_alias1)
