# A top-level def of a private Kernel name (like `format` or `sprintf`) made
# public via `class Object; public :format; end` or top-level `public :sprintf`
# must remain reachable from inside method bodies and lambdas on explicit
# receivers (both direct calls and `public_send`), while a conditional visibility
# word still gates the call at run time.

def format(*a) = [:top_format, a]
def sprintf(*a) = [:top_sprintf, a]
def warn(*a) = [:top_warn, a]
def abort(*a) = [:top_abort, a]

class C; end
class Object
  public :format
end
public :sprintf
public :warn if ARGV.empty?
public :abort if !ARGV.empty?

def go_c_ps = C.new.public_send(:format, "%d", 7)
def go_c_dir = C.new.format("%d", 7)
def go_int_ps = 5.public_send(:format, "%d", 7)
def go_nil_ps = nil.public_send(:format, "%d", 7)
def go_str_ps = "x".public_send(:sprintf, "%s", "hi")
def go_cond_on = C.new.public_send(:warn, "w")
def go_cond_off = C.new.public_send(:abort, "a")

pr = -> { C.new.public_send(:format, "%s", "ok") }

p [:c_ps, go_c_ps]
p [:c_dir, go_c_dir]
p [:int_ps, go_int_ps]
p [:nil_ps, go_nil_ps]
p [:str_ps, go_str_ps]
p [:cond_on, go_cond_on]
p [:cond_off, (go_cond_off rescue $!.message)]
p [:lambda_ps, pr.call]

# A private top-level def of a Kernel name still raises when called with an explicit receiver
def sleep(*a) = [:top_sleep, a]
def go_priv = C.new.public_send(:sleep, 1)
p [:priv, (go_priv rescue $!.message)]

# With method_missing on the receiver class, a live public top-level def of a
# Kernel name wins over method_missing inside a method body, while a private
# Kernel function still routes to method_missing.
class WithMM
  def method_missing(m, *a) = [:mm, m, a]
end
def go_mm_pub(o) = o.format("hi")
def go_mm_priv(o) = o.sleep(1)
p [:mm_pub, go_mm_pub(WithMM.new)]
p [:mm_priv, go_mm_priv(WithMM.new)]
