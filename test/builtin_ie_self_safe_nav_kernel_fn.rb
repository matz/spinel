# Explicit `self.m` / `self&.m` calls to Kernel functions and conversions
# inside `instance_eval` / `instance_exec` on builtin receivers must run with
# self-call visibility (not raise private-method NoMethodError) while honoring
# safe navigation when the receiver is nil and builtin reopens when defined.

p [:int_sn_format, 5.instance_eval { self&.format("%d", 1) }]
p [:int_dot_format, 5.instance_eval { self.format("%d", 1) }]
p [:int_exec_sn_format, 5.instance_exec("x") { |a| self&.format("%s=%d", a, self) }]
p [:int_mixed, 5.instance_eval { [self&.format("%d", 1), to_s] }]
p [:int_sn_integer, 5.instance_eval { self&.Integer("7") }]
p [:int_sn_float, 5.instance_eval { self&.Float("2.5") }]
p [:int_sn_array, 5.instance_eval { self&.Array(3) }]
p [:int_sn_puts, 5.instance_eval { self&.puts("ok") }]

# Safe navigation on nil and nullable String receivers
p [:nil_sn_format, nil.instance_eval { self&.format("%d", 1) }]
s_present = "hi"
s_present = nil if ARGV.size > 9
s_nil = nil
s_nil = "hi" if ARGV.size > 9
p [:str_present, s_present.instance_eval { self&.format("%s!", self) }]
p [:str_nil, s_nil.instance_eval { self&.format("%s!", self) }]

# Safe navigation short-circuits argument evaluation on nil
log = []
p [:nil_short_circuit, s_nil.instance_eval { self&.format((log << :arg; "%d"), 1) }, log]
p [:present_evals_arg, s_present.instance_eval { self&.format((log << :arg2; "%d"), 2) }, log]

# String/Array/Symbol builtin receivers
p [:str_sn_format, "abc".instance_eval { [self&.format("%s", upcase), length] }]
p [:arr_sn_format, [1, 2].instance_eval { self&.format("%d", size) }]
p [:sym_sn_format, :ok.instance_eval { self&.format("%s", name) }]
