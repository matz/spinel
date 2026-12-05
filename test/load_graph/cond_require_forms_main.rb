# Conditional, loop, iterator, and rescued-begin requires place their files as
# may-versions in region 0, so calls raise NoMethodError when the require did
# not run and succeed once it runs (including mid-loop).
def err(e = $!) = e.is_a?(NameError) ? [e.class, e.name] : e.class

class CondForm; end

require_relative "cond_require_forms_a_lib" if ARGV.size > 0
ARGV.size > 0 && require_relative("cond_require_forms_b_lib")
case ARGV.size
when 1
  require_relative "cond_require_forms_c_lib"
end
i = 0
while i < ARGV.size
  require_relative "cond_require_forms_d_lib"
  x = require_relative("cond_require_forms_e_lib")
  p x
  i += 1
end
ARGV.each { require_relative "cond_require_forms_f_lib" }
0.times { require_relative "cond_require_forms_g_lib" }
begin
  raise if ARGV.empty?
  require_relative "cond_require_forms_h_lib"
rescue
end

o = CondForm.new
p((o.from_mod_if rescue err))
p((o.from_and rescue err))
p((o.from_case rescue err))
p((o.from_while rescue err))
p((o.from_val_while rescue err))
p((o.from_each rescue err))
p((o.from_zero_times rescue err))
p((o.from_rescue rescue err))

j = 0
while j < 2
  p((o.from_mid_while rescue err))
  require_relative "cond_require_forms_i_lib" if j == 0
  j += 1
end
