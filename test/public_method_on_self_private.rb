# public_method refuses a private or protected method whatever its receiver,
# self and no receiver included.
class Plain
  def self.shown = 1
  def self.cond = 2
  class << self
    private :cond if ARGV.size == 0
  end
  def self.run
    p self.public_method(:shown).call
    p public_method(:shown).call
    begin; p self.public_method(:cond).call; rescue NameError => e; p e.class; end
    begin; p public_method(:cond).call; rescue NameError => e; p e.class; end
  end
end
Plain.run

class Upper
  def self.cond = 3
  class << self
    private :cond if ARGV.size == 0
  end
  def self.run = self.public_method(:cond)
end
class Lower < Upper
end
begin; p Lower.run.call; rescue NameError => e; p e.class; end

class Inst
  def pub = 4
  private def priv = 5
  protected def prot = 6
  def cond = 7
  private :cond if ARGV.size == 0
  def t(n)
    yield
  rescue NameError => e
    p [n, e.class]
  end
  def run
    p self.public_method(:pub).call
    p public_method(:pub).call
    t(:priv) { p self.public_method(:priv).call }
    t(:bare) { p public_method(:priv).call }
    t(:prot) { p self.public_method(:prot).call }
    t(:cond) { p self.public_method(:cond).call }
    p self.method(:priv).call, method(:prot).call
  end
end
Inst.new.run
