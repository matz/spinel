# Two-version top-level defs whose visibility changes across redefinitions must
# check visibility at run time for `public_send` (literal and dynamic) and
# explicit-receiver calls inside class methods, matching CRuby.

def tr = yield rescue $!.message[0, 70]

# 1. Self-reading top-level def: public -> private
public def early(x) = [:early, self.class, x]
class R
  def go(m) = public_send(m, 2)
  def gl = public_send(:early, 2)
  def gs = self.early(2) rescue $!.message
  def gr(o) = o.early(2)
end
p [:s1, tr { R.new.go(:early) }, tr { R.new.gl }, tr { R.new.gs }, tr { R.new.gr(R.new) }]
private def early(x) = [:gone, x]
p [:s2, tr { R.new.go(:early) }, tr { R.new.gl }, tr { R.new.gs }, tr { R.new.gr(R.new) }]

# 2. Non-self-reading top-level def: public -> private
public def plain_fn(x) = [:p1, x]
class P
  def go(m) = public_send(m, 3)
  def gl = public_send(:plain_fn, 3)
end
p [:p1, tr { P.new.go(:plain_fn) }, tr { P.new.gl }]
private def plain_fn(x) = [:p2, x]
p [:p2, tr { P.new.go(:plain_fn) }, tr { P.new.gl }]

# 3. Private -> public redefinition
private def flip(x) = [:f1, x]
class F
  def go(m) = public_send(m, 4)
  def gl = public_send(:flip, 4)
end
p [:f1, tr { F.new.go(:flip) }, tr { F.new.gl }]
public def flip(x) = [:f2, self.class, x]
p [:f2, tr { F.new.go(:flip) }, tr { F.new.gl }]

# 4. Public -> protected on Object: public_send refuses, explicit same-class allows
public def prot_fn(x) = [:pr1, self.class, x]
class Q
  def gl = public_send(:prot_fn, 5)
  def gq(o) = o.prot_fn(5)
end
p [:q1, tr { Q.new.gl }, tr { Q.new.gq(Q.new) }]
class Object
  protected def prot_fn(x) = [:pr2, self.class, x]
end
p [:q2, tr { Q.new.gl }, tr { Q.new.gq(Q.new) }]

# 5. Private own accessor on receiver class must not be bypassed by faced Object#name
public def token = :obj_pub
private def token = :obj_priv
class Holder
  attr_reader :token
  private :token
  def initialize(v) = (@token = v)
end
p [:acc, tr { Holder.new(:sec).public_send(:token) }, Holder.new(:sec).send(:token)]

# 6. Class-level private/protected declaration without own def must not be bypassed
#    even while Object's faced entry is on its public version
public def pub_tok = :obj_pub_tok
class PrivWrap
  private :pub_tok
end
class ProtWrap
  protected :pub_tok
end
p [:wrap1, tr { PrivWrap.new.public_send(:pub_tok) }, tr { ProtWrap.new.public_send(:pub_tok) }, PrivWrap.new.send(:pub_tok)]
private def pub_tok = :obj_priv_tok
p [:wrap2, tr { PrivWrap.new.public_send(:pub_tok) }, tr { ProtWrap.new.public_send(:pub_tok) }, PrivWrap.new.send(:pub_tok)]
