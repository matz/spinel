# A super in method_missing that reaches BasicObject#method_missing words
# the error for a private or protected method as CRuby does.
class K
  def method_missing(n, *a) = n == :zz ? :mm : super
  def pub = :pub
  private def q = :q
  protected def r = :r
end

class L < K
end

[K, L].each do |c|
  o = [c, c][ARGV.size].new
  p o.zz
  p o.pub
  [:q, :r, :nope].each do |m|
    begin
      o.public_send(m)
    rescue NoMethodError => e
      p e.message, e.name
    end
  end
  begin
    o.q
  rescue NoMethodError => e
    p e.message
  end
  begin
    o.r
  rescue NoMethodError => e
    p e.message
  end
  begin
    o.nope(1)
  rescue NoMethodError => e
    p e.message, e.args
  end
end

# a class's own private_method_defined? does not run for the message
class Kq
  def self.private_method_defined?(*) = raise("own")
  def self.protected_method_defined?(*) = raise("own")
  def method_missing(n, *a) = super
  private def q = :q
end
begin
  [Kq, Kq][ARGV.size].new.q
rescue NoMethodError => e
  p e.message
end

# the wording follows the name method_missing received: a forwarded other
# name keeps "undefined method"
class Kn
  def method_missing(n, *a) = n == :absent ? super(:hidden) : super(n, *a)
  private def hidden = 1
end
class Kb
  def method_missing(n, *a) = super
  private def hidden = 1
end
[[Kn, :absent], [Kn, :hidden], [Kb, :hidden]].each do |c, m|
  begin
    [c, c][ARGV.size].new.public_send(m)
  rescue NoMethodError => e
    p e.message
  end
end
begin
  [Kb, Kb][ARGV.size].new.send(:method_missing, :hidden)
rescue NoMethodError => e
  p e.message
end

# a body that rewrites the name forwards another one: the plain message
class Kr
  def method_missing(n, *a)
    n = :hidden if n == :absent
    super(n, *a)
  end
  private def hidden = 1
end
class Kb2
  def method_missing(n, *a)
    [1].each { n = :hidden } if n == :absent
    super
  end
  private def hidden = 1
end
[Kr, Kb2].each do |c|
  begin
    [c, c][ARGV.size].new.absent
  rescue NoMethodError => e
    p e.message
  end
end

# the wording is the called name's, and the message names the forwarded one
class Kd
  def method_missing(n, *a) = super(:other)
  private def hidden = 1
  protected def prot = 1
end
kd = [Kd, Kd][ARGV.size].new
begin; kd.hidden; rescue NoMethodError => e; p e.message; end
begin; kd.prot; rescue NoMethodError => e; p e.message; end
begin; kd.absent; rescue NoMethodError => e; p e.message; end
begin
  [Kr, Kr][ARGV.size].new.public_send(:hidden)
rescue NoMethodError => e
  p e.message
end

# a private def under a run-time condition that did not run: the plain message
class Kc
  def method_missing(n, *a) = super
  if ARGV.size > 5
    private def hidden = 1
  end
end
begin
  [Kc, Kc][ARGV.size].new.hidden
rescue NoMethodError => e
  p e.message
end
