# Instance-side public_method visibility cells with method-body private,
# protected, and public (external, bare, self., internal call, instance_eval,
# Method#arity, and receiver evaluation order on NameError).

class PubInst
  def pm(a, b); a + b; end
  def self.hide; private :pm; end
  def self.prot; protected :pm; end
  def self.show; public :pm; end
  def via_bare; public_method(:pm).call(2, 3); end
  def via_self; self.public_method(:pm).arity; end
  def internal; pm(1, 2); end
  def eval_other(other); other.instance_eval { public_method(:pm).call(10, 20) }; end
end

class PubOther
  def pm(a, b); a * b; end
end

$pub_evals = 0
def fetch_pub(o)
  $pub_evals += 1
  o
end

pi = PubInst.new
p [:pub1, pi.internal, fetch_pub(pi).public_method(:pm).call(4, 5), pi.via_bare, pi.via_self, $pub_evals]
PubInst.hide
begin
  fetch_pub(pi).public_method(:pm)
rescue NameError => e
  p [:pub_priv, e.class.name, e.name, e.message.include?("private"), $pub_evals]
end
p [:pub_priv_self, pi.eval_other(PubOther.new), (pi.via_bare rescue $!.class.name), (pi.via_self rescue $!.class.name), (pi.public_method(:pm).arity rescue $!.class.name)]
PubInst.prot
begin
  fetch_pub(pi).public_method(:pm)
rescue NameError => e
  p [:pub_prot, e.class.name, e.name, e.message.include?("protected"), $pub_evals]
end
PubInst.show
p [:pub2, fetch_pub(pi).public_method(:pm).call(6, 7), pi.via_bare, pi.via_self, $pub_evals]
