# A bare call that raises on every self it runs with (a public_send of a
# private method, a name nothing defines) gives no value to the join it
# stands in: a rescue modifier, a begin, a ternary, an if, a case, a
# method's or a block's tail keep the other arms' type, as for a raise.
# A call that raises only sometimes still widens the join.
module K1
  def self.secret = :ok
  private_class_method :secret
  def self.go = (public_send(:secret) rescue :rsecret)
  def self.gi = (public_send(:secret) rescue 7) + 1
  def self.gm = (nosuch_k1(1) rescue :miss)
end
class C1
  def self.secret = :ok
  private_class_method :secret
  def self.go = (public_send(:secret) rescue :rsecret)
  def iv = (nosuch_c rescue 3.5)
end
p K1.go, K1.gi, K1.gm, C1.go, C1.new.iv
module K2
  def self.secret = :ok
  private_class_method :secret
  def self.go
    begin
      public_send(:secret)
    rescue NoMethodError => e
      e.message.size > 3 ? :big : :small
    end
  end
  def self.gm
    begin
      nosuch_k2
    rescue NameError
      42
    else
      7
    end
  end
end
p K2.go, K2.gm, K2.gm + 1
module K3
  def self.secret = :ok
  private_class_method :secret
  def self.go(c) = c ? public_send(:secret) : :t
  def self.gi(c) = c ? 5 : nosuch_k3(c)
  def self.gn(c, d) = c ? (d ? :a : nil) : public_send(:secret)
end
p K3.go(false), K3.gi(true) + 1, K3.gn(true, true), K3.gn(true, false)
p((K3.go(true) rescue $!.class), (K3.gi(false) rescue $!.class), (K3.gn(false, 1) rescue $!.class))
module K4
  def self.secret = :ok
  private_class_method :secret
  def self.go(c)
    if c
      public_send(:secret)
    elsif c.nil?
      :n
    else
      :t
    end
  end
  def self.gc(x)
    case x
    when Integer then x * 2
    when String then nosuch_k4(x)
    else 0
    end
  end
  def self.gu(c)
    unless c then [1, 2] else public_send(:secret) end
  end
end
p K4.go(false), K4.go(nil), K4.gc(4) + 1, K4.gc(:a), K4.gu(false).sum
p((K4.go(1) rescue $!.class), (K4.gc("s") rescue $!.class), (K4.gu(1) rescue $!.class))
module K5
  def self.secret = :ok
  private_class_method :secret
  def self.ga(c) = c && public_send(:secret)
  def self.go(c) = c || nosuch_k5
  def self.gp(c) = (c > 1 && public_send(:secret)) || :fallback
end
p K5.ga(false), K5.ga(nil), K5.go(3) + 1, K5.gp(0)
p((K5.ga(1) rescue $!.class), (K5.go(nil) rescue $!.class), (K5.gp(5) rescue $!.class))
module K6
  def self.secret = :ok
  private_class_method :secret
  def self.gt(c)
    return :early if c
    public_send(:secret)
  end
  def self.gr(c)
    return c * 2 if c > 0
    nosuch_k6(c)
  end
  def self.gb(a) = a.map { |x| x > 0 ? x * 3 : nosuch_k6(x) }
  def self.gs(a) = a.map { |x| next :n if x > 0; public_send(:secret) }
  def self.gy = yield
  def self.gz(c) = gy { c ? :y : public_send(:secret) }
end
p K6.gt(true), K6.gr(2) + 1, K6.gb([1, 2]).sum, K6.gs([1]), K6.gz(true)
p((K6.gt(false) rescue $!.class), (K6.gr(0) rescue $!.class), (K6.gb([0]) rescue $!.class), (K6.gs([0]) rescue $!.class), (K6.gz(false) rescue $!.class))
module K7
  def self.secret = :ok
  private_class_method :secret
  def self.gp(c, v) = c ? v : public_send(:secret)
  def self.gq(v) = (v.nil? ? nosuch_k7 : v)
end
p K7.gp(true, 1), K7.gp(true, "s"), K7.gp(true, nil), K7.gq(2), K7.gq(:x)
p((K7.gp(false, 1) rescue $!.class), (K7.gq(nil) rescue $!.class))
module K8
  def self.maybe(c)
    raise ArgumentError, "no" if c
    :fine
  end
  def self.go(c) = c > 5 ? maybe(c > 7) : 3
  def self.gr(c) = (maybe(c) rescue 9)
end
class B8
  def run(c) = c ? sub_only : 4
end
class D8 < B8
  def sub_only = :sub
end
p K8.go(6), K8.go(1), K8.gr(false), K8.gr(true), D8.new.run(true), B8.new.run(false)
p((K8.go(9) rescue $!.class), (B8.new.run(true) rescue $!.class))
x8 = [K8.go(6), K8.go(1)]
p x8

# An empty literal the join keeps alone is the container: stored in an ivar
# that takes any element later, or a method's answer.
class E9
  def initialize(q)
    @a = (q ? _x9 : [])
    @b = case q when 1 then _x9 else [] end
    @c = (q ? raise("no") : [])
    @d = if q then _x9 else [] end
    @h = (q ? raise("no") : {})
  end
  def mk(q) = (q ? _x9 : [])
  def mc(q) = case q when 1 then raise("no") else [] end
  def all = [@a, @b, @c, @d, @h]
end
e9 = E9.new(nil)
e9.all[0] << 1
e9.all[1] << 2
e9.all[2] << "s"
e9.all[3] << :t
e9.all[4][:k] = 5
p e9.all
m9 = e9.mk(nil)
m9 << 3
p m9
n9 = e9.mc(2)
n9 << 4
p n9
# An empty literal as the rescue arm is the container
p((nosuch_r1 rescue []))
p((nosuch_r2 rescue {}))
r1 = (nosuch_r3 rescue [])
r1 << 1
p r1
r2 = (nosuch_r4 rescue {})
r2[:k] = 2
p r2
p [(nosuch_r5 rescue []), (nosuch_r6 rescue {})]
