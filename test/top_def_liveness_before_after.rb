# Top-level defs take effect only when their `def` statement executes:
# explicit-receiver calls and `public_send` executed before the `def` runs
# raise "undefined method ... for <recv>", while the same calls executed after
# the `def` runs raise "private method ... called for <recv>" (for private defs)
# or invoke the method (for public defs).

class Box; end
class Blank < BasicObject; end

def tr
  yield
rescue NoMethodError => e
  [:nme, e.message, e.name, e.args]
end

def tr_msg
  yield
rescue NoMethodError => e
  [:nme, e.message, e.name]
end

# 1. Private self-reading top-level def called before and after def
def call_priv_self = 5.later_priv_self(4)
p [:a1, tr { call_priv_self }]
def later_priv_self(x) = [:later_priv_self, self.class, x]
p [:a2, tr { call_priv_self }]

# 2. Private self-free top-level def on Integer, nil, user object, class, boxed receivers
def call_priv_int = 5.later_priv(4)
def call_priv_nil = nil.later_priv(4)
def call_priv_obj = Box.new.later_priv(4)
def call_priv_cls = Integer.later_priv(4)
def call_priv_box(r) = r.later_priv(4)
def call_priv_se(log)
  (log << :r; 5).later_priv((log << :a; 4))
end

box_recvs = [5, nil, true, Box.new, Blank.new]
log1 = []
p [:p1_int, tr { call_priv_int }]
p [:p1_nil, tr { call_priv_nil }]
p [:p1_obj, tr { call_priv_obj }]
p [:p1_cls, tr { call_priv_cls }]
p [:p1_box, box_recvs.map { |r| tr { call_priv_box(r) } }]
p [:p1_se, tr { call_priv_se(log1) }, log1]

def later_priv(x) = [:later_priv, x]

log2 = []
p [:p2_int, tr { call_priv_int }]
p [:p2_nil, tr { call_priv_nil }]
p [:p2_obj, tr { call_priv_obj }]
p [:p2_cls, tr { call_priv_cls }]
p [:p2_box, box_recvs.map { |r| tr { call_priv_box(r) } }]
p [:p2_se, tr { call_priv_se(log2) }, log2]

# 3. Public self-reading top-level def: receiver description before def, dispatch after
def call_pub_self(r) = r.later_pub_self(4)
def call_pub_self_int = 5.later_pub_self(4)
pub_recvs = [5, nil, true, Box.new, Integer]
p [:b1_int, tr { call_pub_self_int }]
p [:b1_box, pub_recvs.map { |r| tr { call_pub_self(r) } }]
public def later_pub_self(x) = [:later_pub_self, self.class, x]
p [:b2_int, call_pub_self_int]
p [:b2_box, pub_recvs.map { |r| call_pub_self(r) }]

# 4. Receiverless public_send before and after private top-level def
def call_ps = public_send(:later_ps, 4)
def call_ps_se(log) = public_send(:later_ps, (log << :a; 4))
log_ps1 = []
p [:c0_top, tr_msg { public_send(:later_ps, 4) }]
p [:c1_def, tr_msg { call_ps }]
p [:c1_se, tr_msg { call_ps_se(log_ps1) }, log_ps1]
def later_ps(x) = [:later_ps, x]
log_ps2 = []
p [:c2_def, tr_msg { call_ps }]
p [:c2_se, tr_msg { call_ps_se(log_ps2) }, log_ps2]

# 5. Public self-free top-level def called before and after def
def call_pub_plain = 5.later_pub_plain(4)
def call_pub_plain_nil = nil.later_pub_plain(4)
p [:d1_int, tr { call_pub_plain }]
p [:d1_nil, tr { call_pub_plain_nil }]
public def later_pub_plain(x) = [:later_pub_plain, x]
p [:d2_int, call_pub_plain]
p [:d2_nil, call_pub_plain_nil]

# 6. Conditional private and public top-level defs
def call_cond_priv = 5.cond_priv(7)
i = 0
while i < 2
  if i == 1
    def cond_priv(x) = [:cp, x]
  end
  p [:e_priv, i, tr { call_cond_priv }]
  i += 1
end

def call_cond_pub_off = 5.cond_pub_off(7)
if ARGV.size > 0
  public def cond_pub_off(x) = [:cpub_off, x]
end
p [:e_pub_off, tr { call_cond_pub_off }]

def call_cond_pub_on = 5.cond_pub_on(7)
p [:e_pub_on0, tr { call_cond_pub_on }]
if ARGV.size == 0
  public def cond_pub_on(x) = [:cpub_on, x]
end
p [:e_pub_on1, call_cond_pub_on]
