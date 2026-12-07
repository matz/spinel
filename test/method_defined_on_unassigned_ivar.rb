# method_defined? and its kin sent to an instance variable nothing assigns: nil has none, so each is a NoMethodError
# (the call used to leave a C int where a class value goes, and the C did not compile)
class Cache
  def initialize
    @seen = {}
  end
  def plain(n) = @cache.method_defined?(n)
  def either(n) = @cache.method_defined?(n) || @seen[n]
  def priv(n) = @cache.private_method_defined?(n)
  def pub(n) = @cache.public_method_defined?(n, false)
  def prot(n) = @cache.protected_method_defined?(n)
end
c = Cache.new
%i[plain either priv pub prot].each do |m|
  begin
    p c.send(m, :x)
  rescue NoMethodError => e
    puts e.message
  end
end

# the arguments run after the receiver and before the raise
def side(v)
  puts "side #{v}"
  v
end
class Cache
  def eff(n) = @cache.method_defined?(side(n))
  def eff2(n) = @cache.public_method_defined?(n, side(true))
  def eff3 = nil.protected_method_defined?(side(:q))
end
[[:eff, :x], [:eff2, :y], [:eff3]].each do |m, *a|
  begin
    p c.send(m, *a)
  rescue NoMethodError => e
    puts e.message
  end
end

# a safe-navigation call on nil skips its arguments and returns nil
class Cache
  def safe(n) = @cache&.method_defined?(side(n))
end
p c.safe(:z)
