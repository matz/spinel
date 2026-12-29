# String mutators (delete_prefix!, delete_suffix!, prepend, replace) evaluate
# their argument, raise FrozenError on a frozen receiver ahead of #to_str and
# TypeError, and coerce the argument ahead of reading a mutable receiver.

def pick(i) = ["ab", 1][i]

class LogToStr
  def initialize(log, target, action, ret)
    @log = log; @target = target; @action = action; @ret = ret
  end
  def to_str
    @log << :to_str
    @target.freeze if @action == :freeze
    @target.replace("apple") if @action == :replace
    @ret
  end
end

# Frozen handle + boxed non-String / literal non-String in statement position
f1 = +"abc"
f1.freeze
p [:stmt_handle_dpfx, (begin; f1.delete_prefix!(pick(1)); :ok; rescue Exception => e; e.class; end)]
p [:stmt_handle_dsfx, (begin; f1.delete_suffix!(pick(1)); :ok; rescue Exception => e; e.class; end)]
p [:stmt_handle_prepend, (begin; f1.prepend(pick(1)); :ok; rescue Exception => e; e.class; end)]
p [:stmt_handle_replace, (begin; f1.replace(pick(1)); :ok; rescue Exception => e; e.class; end)]
p [:stmt_handle_dpfx_nil, (begin; f1.delete_prefix!(nil); :ok; rescue Exception => e; e.class; end)]
p [:stmt_handle_dpfx_int, (begin; f1.delete_prefix!(123); :ok; rescue Exception => e; e.class; end)]

# Frozen handle in expression position
f2 = +"abc"
f2.freeze
p [:expr_handle_dpfx, (begin; r = f2.delete_prefix!(pick(1)); r; rescue Exception => e; e.class; end)]
p [:expr_handle_dsfx, (begin; r = f2.delete_suffix!(pick(1)); r; rescue Exception => e; e.class; end)]

# Frozen handle + object with #to_str: FrozenError runs before #to_str
log = []
f3 = +"abc"
f3.freeze
p [:frozen_tostr_dpfx, (begin; f3.delete_prefix!(LogToStr.new(log, f3, nil, "a")); :ok; rescue Exception => e; e.class; end), log]
p [:frozen_tostr_dsfx, (begin; f3.delete_suffix!(LogToStr.new(log, f3, nil, "c")); :ok; rescue Exception => e; e.class; end), log]
p [:frozen_tostr_prepend, (begin; f3.prepend(LogToStr.new(log, f3, nil, "x")); :ok; rescue Exception => e; e.class; end), log]
p [:frozen_tostr_replace, (begin; f3.replace(LogToStr.new(log, f3, nil, "x")); :ok; rescue Exception => e; e.class; end), log]

# Frozen receiver + side-effecting argument expression: argument runs before FrozenError
def mk_arg(log)
  log << :eval_arg
  ["ab", 1][1]
end
log2 = []
f4 = +"abc"
f4.freeze
p [:frozen_eval_handle_dpfx, (begin; f4.delete_prefix!(mk_arg(log2)); :ok; rescue Exception => e; e.class; end), log2]
log3 = []
f5 = "abc".freeze
p [:frozen_eval_plain_dpfx, (begin; f5.delete_prefix!(mk_arg(log3)); :ok; rescue Exception => e; e.class; end), log3]
log4 = []
f6 = "abc".freeze
p [:frozen_eval_plain_dsfx, (begin; f6.delete_suffix!(mk_arg(log4)); :ok; rescue Exception => e; e.class; end), log4]

# Unfrozen handle + boxed #to_str mutating the receiver
log5 = []
u1 = +"banana"
a1 = [LogToStr.new(log5, u1, :replace, "a"), "x"][0]
u1.delete_prefix!(a1)
p [:mut_stmt_dpfx, u1, log5]

log6 = []
u2 = +"banana"
a2 = [LogToStr.new(log6, u2, :replace, "e"), "x"][0]
u2.delete_suffix!(a2)
p [:mut_stmt_dsfx, u2, log6]

log7 = []
u3 = +"banana"
a3 = [LogToStr.new(log7, u3, :replace, "X"), "x"][0]
u3.prepend(a3)
p [:mut_stmt_prepend, u3, log7]

# Unfrozen handle + non-String / nil argument raises TypeError
u4 = +"abc"
p [:unfrozen_type_dpfx, (begin; u4.delete_prefix!(pick(1)); :ok; rescue Exception => e; e.class; end)]
p [:unfrozen_type_dsfx, (begin; u4.delete_suffix!(pick(1)); :ok; rescue Exception => e; e.class; end)]
p [:unfrozen_type_prepend, (begin; u4.prepend(pick(1)); :ok; rescue Exception => e; e.class; end)]
p [:unfrozen_nil_dpfx, (begin; u4.delete_prefix!(nil); :ok; rescue Exception => e; e.class; end)]

def maybe_str(flag) = flag ? "a" : nil
f7 = +"abc"
f7.freeze
p [:frozen_nil_str_dpfx, (begin; f7.delete_prefix!(maybe_str(false)); :ok; rescue Exception => e; e.class; end)]
u5 = +"abc"
p [:unfrozen_nil_str_dpfx, (begin; u5.delete_prefix!(maybe_str(false)); :ok; rescue Exception => e; e.class; end)]
