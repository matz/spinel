# nil.instance_eval and ivar-bearing builtin instance_eval blocks must dispatch
# receiverless calls and public_send on the rebound self rather than falling
# back to main's singleton methods or private Kernel/Object methods.

def self.secret = :s
def self.pub_ms = :pm
class << self; private :secret; end
def top_priv = :tp

p [:nil_priv, (begin; nil.instance_eval { public_send(:secret) }; rescue NoMethodError; :rn; end)]
p [:nil_pub, (begin; nil.instance_eval { public_send(:pub_ms) }; rescue NoMethodError; :rn; end)]
p [:nil_bare, (begin; nil.instance_eval { pub_ms }; rescue NameError; :rn; end)]
p [:nil_top_bare, (begin; nil.instance_eval { top_priv }; rescue NameError; :rn; end)]
p [:nil_top_ps, (begin; nil.instance_eval { public_send(:top_priv) }; rescue NoMethodError; :rn; end)]
p [:nil_to_s, nil.instance_eval { to_s }]
p [:nil_self, nil.instance_eval { self }]
p [:nil_ivar, (begin; nil.instance_eval { @x; public_send(:secret) }; rescue NoMethodError; :rn; end)]
p [:int_ivar, (begin; 1.instance_eval { @x; public_send(:secret) }; rescue NoMethodError; :ri; end)]
p [:nil_array_ps, (begin; nil.instance_eval { public_send(:Array, nil) }; rescue NoMethodError; :rna; end)]
p [:nil_puts_ps, (begin; nil.instance_eval { public_send(:puts, "no") }; rescue NoMethodError; :rnp; end)]
bx_nil = [nil, 1][0]
bx_int = [nil, 1][1]
p [:bx_nil_priv, (begin; bx_nil.instance_eval { public_send(:secret) }; rescue NoMethodError; :rbn; end)]
p [:bx_nil_pub, (begin; bx_nil.instance_eval { public_send(:pub_ms) }; rescue NoMethodError; :rbn; end)]
p [:bx_int_pub, (begin; bx_int.instance_eval { public_send(:pub_ms) }; rescue NoMethodError; :rbi; end)]
p [:bx_int_top_ps, (begin; bx_int.instance_eval { public_send(:top_priv) }; rescue NoMethodError; :rbi; end)]
