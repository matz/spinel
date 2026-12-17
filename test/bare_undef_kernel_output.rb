# Verify bare undef on Kernel output and builtin methods raises NoMethodError /
# NameError or dispatches to method_missing instead of calling Kernel builtins
# (matching CRuby 4.0).

def warn(x)
  [:top_warn, x]
end

class UndefPuts
  undef puts
  def stmt_call
    puts "should not print"
  end
  def parens_call
    puts()
  end
  def vcall_puts
    puts
  end
  def send_puts
    send(:puts, 1)
  end
  def public_send_puts
    public_send(:puts, 1)
  end
end

class UndefValOutputs
  undef p
  undef print
  undef warn
  undef printf
  undef putc
  def call_p; x = p(1); x; end
  def call_print; print "x"; end
  def call_warn; x = warn("w"); x; end
  def call_printf; printf("%d\n", 1); end
  def call_putc; x = putc("a"); x; end
end

class UndefKernelFn
  undef rand
  undef exit
  undef raise
  def call_rand; rand(10); end
  def call_exit; exit(0); end
  def call_raise; raise("boom"); end
end

class UndefWithMM
  undef puts
  def method_missing(m, *a)
    @log << [m, a]
    :mm_ok
  end
  def run
    @log = []
    puts 1
    r = puts 2
    [@log, r]
  end
end

class BaseUndef
  undef puts
  def run
    puts "base"
  end
end

class SubInheritsUndef < BaseUndef
end

class DeadUndef
  if false
    undef puts
  end
  def run
    puts "dead_undef_ok"
  end
end

def catch_nm
  yield
  :no_error
rescue NoMethodError => e
  [e.class.name, e.name, e.args, e.receiver.class.name,
   e.message.include?("undefined method"), !e.message.include?("private method")]
rescue NameError => e
  [e.class.name, e.name, e.receiver.class.name,
   e.message.include?("undefined local variable or method")]
end

u = UndefPuts.new
p [:stmt_puts, catch_nm { u.stmt_call }]
p [:parens_puts, catch_nm { u.parens_call }]
p [:vcall_puts, catch_nm { u.vcall_puts }]
p [:send_puts, catch_nm { u.send_puts }]
p [:pub_send_puts, catch_nm { u.public_send_puts }]

v = UndefValOutputs.new
p [:val_p, catch_nm { v.call_p }]
p [:stmt_print, catch_nm { v.call_print }]
p [:val_warn_top, catch_nm { v.call_warn }]
p [:stmt_printf, catch_nm { v.call_printf }]
p [:val_putc, catch_nm { v.call_putc }]

k = UndefKernelFn.new
p [:undef_rand, catch_nm { k.call_rand }]
p [:undef_exit, catch_nm { k.call_exit }]
p [:undef_raise, catch_nm { k.call_raise }]

p [:undef_mm, UndefWithMM.new.run]
p [:base_undef, catch_nm { BaseUndef.new.run }]
p [:sub_undef, catch_nm { SubInheritsUndef.new.run }]
p [:top_warn_live, warn("ok")]
DeadUndef.new.run
