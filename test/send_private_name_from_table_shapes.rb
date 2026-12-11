# A send whose name is read out of a table built by interpolation, reached through
# a receiver-less call, an ivar or constant table, a class method on a constant,
# a literal Array or Hash around a call, an instance method, a read of an ivar
# table's element (`@tb[:x][key]`) or an attr_reader (`o.tb[key]`): public,
# private and protected targets run and an unknown name raises, as in CRuby.
def t(l); puts "#{l}: #{yield.inspect}"; rescue Exception => e; puts "#{l}: #{e.class} #{e.message[0,70].gsub(/0x\h+/,"0xX")}"; end
module Shape1
class M
  def self.tbl(key) = { pub: ["pu#{'b_'}t", 0], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 2], miss: ["zo#{'rk'}_t", 3] }.fetch(key)
  def tbl(key) = self.class.tbl(key)
  def pub_t(*a) = [:pub, a]
  def blk_t(*a) = yield(*a)
  private def priv_t(*a) = [:priv, a]
  protected def prot_t(*a) = [:prot, a]
  def call_it(key, *a)
    pr = tbl(key)
    send(pr[0], *a)
  end
  def mm(key)
    pr = self.class.tbl(key)
    pr ? send(pr[0], 1) : nil
  end
end
m = M.new
%i[pub priv prot miss].each do |k|
  t("send #{k}") { m.call_it(k, 5) }
  t("mm #{k}") { m.mm(k) }
end
t("lit pub") { m.pub_t(1) }
end
module Shape2
class Base0; def self.tbl(k) = { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] }[k]; end
class M < Base0
  def init = (@tb = { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] })
  def pub_t(*a) = [:pub, a]
  private def priv_t(*a) = [:priv, a]
  protected def prot_t(*a) = [:prot, a]
  def call_it(key, *a)
    pr = @tb[key]
    send(pr[0], *a)
  end
end
m = M.new
m.init if m.respond_to?(:init)
%i[pub priv prot miss].each do |k|
  t("send #{k}") { m.call_it(k, 5) }
end
end
module Shape3
TB = { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] }
class Base0; def self.tbl(k) = { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] }[k]; end
class M < Base0
  
  def pub_t(*a) = [:pub, a]
  private def priv_t(*a) = [:priv, a]
  protected def prot_t(*a) = [:prot, a]
  def call_it(key, *a)
    pr = TB[key]
    send(pr[0], *a)
  end
end
m = M.new
m.init if m.respond_to?(:init)
%i[pub priv prot miss].each do |k|
  t("send #{k}") { m.call_it(k, 5) }
end
end
module Shape4
class Base0; def self.tbl(k) = { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] }[k]; end
class M < Base0
  
  def pub_t(*a) = [:pub, a]
  private def priv_t(*a) = [:priv, a]
  protected def prot_t(*a) = [:prot, a]
  def call_it(key, *a)
    pr = [self.class.tbl(key)].first
    send(pr[0], *a)
  end
end
m = M.new
m.init if m.respond_to?(:init)
%i[pub priv prot miss].each do |k|
  t("send #{k}") { m.call_it(k, 5) }
end
end
module Shape5
class Base0; def self.tbl(k) = { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] }[k]; end
class M < Base0
  
  def pub_t(*a) = [:pub, a]
  private def priv_t(*a) = [:priv, a]
  protected def prot_t(*a) = [:prot, a]
  def call_it(key, *a)
    pr = { x: self.class.tbl(key) }[:x]
    send(pr[0], *a)
  end
end
m = M.new
m.init if m.respond_to?(:init)
%i[pub priv prot miss].each do |k|
  t("send #{k}") { m.call_it(k, 5) }
end
end
module Shape6
class Base0; def self.tbl(k) = { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] }[k]; end
class M < Base0
  
  def pub_t(*a) = [:pub, a]
  private def priv_t(*a) = [:priv, a]
  protected def prot_t(*a) = [:prot, a]
  def call_it(key, *a)
    pr = M.tbl(key)
    send(pr[0], *a)
  end
end
m = M.new
m.init if m.respond_to?(:init)
%i[pub priv prot miss].each do |k|
  t("send #{k}") { m.call_it(k, 5) }
end
end
module Shape7
class Base0; def self.tbl(k) = { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] }[k]; end
class M < Base0
  def tbl_i(k) = self.class.tbl(k)
  def pub_t(*a) = [:pub, a]
  private def priv_t(*a) = [:priv, a]
  protected def prot_t(*a) = [:prot, a]
  def call_it(key, *a)
    pr = tbl_i(key)
    send(pr[0], *a)
  end
end
m = M.new
m.init if m.respond_to?(:init)
%i[pub priv prot miss].each do |k|
  t("send #{k}") { m.call_it(k, 5) }
end
end
module Shape8
class M
  def init = (@tb = { x: { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] } })
  def pub_t(*a) = [:pub, a]
  private def priv_t(*a) = [:priv, a]
  protected def prot_t(*a) = [:prot, a]
  def call_it(key, *a)
    pr = @tb[:x][key]
    send(pr[0], *a)
  end
end
m = M.new
m.init
%i[pub priv prot miss].each do |k|
  t("send #{k}") { m.call_it(k, 5) }
end
end
module Shape9
class T
  attr_reader :tb
  def initialize = (@tb = { pub: ["pu#{'b'}_t", 1], priv: ["pr#{'iv'}_t", 1], prot: ["pr#{'ot'}_t", 1], miss: ["zo#{'rk'}_t", 1] })
end
class M
  def pub_t(*a) = [:pub, a]
  private def priv_t(*a) = [:priv, a]
  protected def prot_t(*a) = [:prot, a]
  def call_it(o, key, *a)
    pr = o.tb[key]
    send(pr[0], *a)
  end
end
m = M.new
o = T.new
%i[pub priv prot miss].each do |k|
  t("send #{k}") { m.call_it(o, k, 5) }
end
end
