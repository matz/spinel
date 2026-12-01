# nil.instance_eval and ivar-bearing builtin instance_eval blocks must dispatch
# receiverless calls and public_send on the rebound self rather than falling
# back to main's singleton methods or private Kernel/Object methods.

def self.secret = :s
def self.pub_ms = :pm
class << self; private :secret; end
def top_priv = :tp

p [:nil_priv, (nil.instance_eval { public_send(:secret) } rescue :rn)]
p [:nil_pub, (nil.instance_eval { public_send(:pub_ms) } rescue :rn)]
p [:nil_bare, (nil.instance_eval { pub_ms } rescue :rn)]
p [:nil_top_bare, (nil.instance_eval { top_priv } rescue :rn)]
p [:nil_top_ps, (nil.instance_eval { public_send(:top_priv) } rescue :rn)]
p [:nil_to_s, nil.instance_eval { to_s }]
p [:nil_self, nil.instance_eval { self }]
p [:nil_ivar, (nil.instance_eval { @x; public_send(:secret) } rescue :rn)]
p [:int_ivar, (1.instance_eval { @x; public_send(:secret) } rescue :ri)]
p [:nil_array_ps, (nil.instance_eval { public_send(:Array, nil) } rescue :rna)]
p [:nil_puts_ps, (nil.instance_eval { public_send(:puts, "no") } rescue :rnp)]
bx_nil = [nil, 1][0]
bx_int = [nil, 1][1]
p [:bx_nil_priv, (bx_nil.instance_eval { public_send(:secret) } rescue :rbn)]
p [:bx_nil_pub, (bx_nil.instance_eval { public_send(:pub_ms) } rescue :rbn)]
p [:bx_int_pub, (bx_int.instance_eval { public_send(:pub_ms) } rescue :rbi)]
p [:bx_int_top_ps, (bx_int.instance_eval { public_send(:top_priv) } rescue :rbi)]
