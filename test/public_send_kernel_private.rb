# public_send onto main or self must refuse private Kernel module functions
# (both in top-level defs and statement position), while Kernel.public_send
# and ordinary send still reach them.

def tr
  yield.inspect
rescue Exception => e
  "#{e.class}: #{e.message}"
end

def tl_arr
  public_send(:Array, nil)
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_self_arr
  self.public_send(:Array, nil)
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_int
  public_send(:Integer, "42")
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_str
  public_send(:String, 123)
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_flt
  public_send(:Float, 1)
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_puts_tail
  public_send(:puts, "no")
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_puts_stmt
  public_send(:puts, "no")
  :after
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_p_stmt
  public_send(:p, "no")
  :after
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_sprintf
  public_send(:sprintf, "%d", 7)
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_rand
  public_send(:rand)
rescue NoMethodError => e
  [:caught, e.message]
end

def tl_arg_order
  log = []
  begin
    public_send(:Array, (log << :arg; nil))
  rescue NoMethodError => e
    [log, e.message]
  end
end

class C
  def go_arr = public_send(:Array, nil)
  def go_self_arr = self.public_send(:Array, nil)

  def go_puts_stmt
    public_send(:puts, "no")
    :after
  rescue NoMethodError => e
    [:caught, e.message]
  end

  def self.c_arr = public_send(:Array, nil)
end

class D
  def puts(x) = [:d_puts, x]
  def go_puts = public_send(:puts, "ok")
end

p [:tl_arr, tl_arr]
p [:tl_self_arr, tl_self_arr]
p [:tl_int, tl_int]
p [:tl_str, tl_str]
p [:tl_flt, tl_flt]
p [:tl_puts_tail, tl_puts_tail]
p [:tl_puts_stmt, tl_puts_stmt]
p [:tl_p_stmt, tl_p_stmt]
p [:tl_sprintf, tl_sprintf]
p [:tl_rand, tl_rand]
p [:tl_arg_order, tl_arg_order]
p [:top_bare_arr, tr { public_send(:Array, nil) }]
p [:top_self_arr, tr { self.public_send(:Array, nil) }]
p [:top_puts_stmt, tr { public_send(:puts, "no"); :after }]
p [:c_arr, tr { C.new.go_arr }]
p [:c_self_arr, tr { C.new.go_self_arr }]
p [:c_puts_stmt, C.new.go_puts_stmt]
p [:c_class_arr, tr { C.c_arr }]
p [:d_puts, D.new.go_puts]
p [:kernel_arr, Kernel.public_send(:Array, nil)]
p [:kernel_str, Kernel.public_send(:String, 123)]
Kernel.public_send(:puts, "kernel_puts_ok")
p [:send_arr, send(:Array, nil)]

# Even when $stdout is reassigned (activating desugar_std_stream_bare_output),
# bare public_send(:puts) on main must still raise NoMethodError while
# Kernel.public_send(:puts) writes through $stdout.
old_out = $stdout
begin
  $stdout = old_out
  r_main = tr { public_send(:puts, "no") }
  Kernel.public_send(:puts, "kernel_stdout_ok")
ensure
  $stdout = old_out
end
p [:stdout_main_puts, r_main]
