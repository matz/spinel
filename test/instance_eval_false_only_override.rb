# FalseClass#instance_eval and FalseClass#instance_exec run for false while true
# runs BasicObject's builtin, for literal and variable TY_BOOL receivers.
class FalseClass
  def instance_eval
    block_given? ? [:false_eval, yield(:from_false)] : :false_no_blk
  end

  def instance_exec(a)
    block_given? ? [:false_exec, yield(a + 100)] : [:false_exec_no_blk, a]
  end
end

def ret_eval(b)
  b.instance_eval { |x| return [:ret_eval, x] }
  :after
end

def ret_exec(b)
  b.instance_exec(5) { |x| return [:ret_exec, x] }
  :after
end

b_true = ARGV.empty? ? true : false
b_false = ARGV.empty? ? false : true

p [:lit_t_eval, true.instance_eval { |x| x }]
p [:lit_f_eval, false.instance_eval { |x| x }]
p [:var_t_eval, b_true.instance_eval { |x| x }]
p [:var_f_eval, b_false.instance_eval { |x| x }]
p [:var_t_next, b_true.instance_eval { |x| next [:n, x] }]
p [:var_f_next, b_false.instance_eval { |x| next [:n, x] }]
p [:var_t_brk, b_true.instance_eval { |x| break [:brk, x] }]
p [:var_f_brk, b_false.instance_eval { |x| break [:brk, x] }]
p [:var_t_ret, ret_eval(b_true)]
p [:var_f_ret, ret_eval(b_false)]

p [:lit_t_exec, true.instance_exec(5) { |x| x * 2 }]
p [:lit_f_exec, false.instance_exec(5) { |x| x * 2 }]
p [:var_t_exec, b_true.instance_exec(5) { |x| x * 2 }]
p [:var_f_exec, b_false.instance_exec(5) { |x| x * 2 }]
p [:var_t_exec_next, b_true.instance_exec(5) { |x| next x * 2 }]
p [:var_f_exec_next, b_false.instance_exec(5) { |x| next x * 2 }]
p [:var_t_exec_brk, b_true.instance_exec(5) { |x| break x * 2 }]
p [:var_f_exec_brk, b_false.instance_exec(5) { |x| break x * 2 }]
p [:var_t_exec_ret, ret_exec(b_true)]
p [:var_f_exec_ret, ret_exec(b_false)]

p [:lit_f_noblk, false.instance_eval, false.instance_exec(7)]
p [:var_f_noblk, b_false.instance_eval, b_false.instance_exec(7)]
p [:lit_t_eval_err, (begin; true.instance_eval; rescue ArgumentError => e; e.class; end)]
p [:lit_t_exec_err, (begin; true.instance_exec(7); rescue LocalJumpError => e; e.class; end)]
p [:var_t_eval_err, (begin; b_true.instance_eval; rescue ArgumentError => e; e.class; end)]
p [:var_t_exec_err, (begin; b_true.instance_exec(7); rescue LocalJumpError => e; e.class; end)]
