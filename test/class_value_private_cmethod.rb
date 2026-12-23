# A private or protected class method called on a class a parameter holds:
# `private` in `class << self`, an extended module's, private_class_method.
module Ext
  def ext_pub = 1
  private def ext_priv = 2
  protected def ext_prot = 3
end

class Base
  extend Ext
  class << self
    def pub = 4
    def own = priv + self.priv + pcm
    def peer(o) = o.prot
    private
    def priv = 5
    def args(a, k: 0) = a + k
    protected
    def prot = 6
  end
  def self.pcm = 7
  private_class_method :pcm
end

class Sub < Base
  public_class_method :pcm
  class << self
    public :priv
    private :pub
  end
end

module Mod
  def self.mod_priv = 8
  private_class_method :mod_priv
end

def t
  yield
rescue NameError => e
  "#{e.class}: #{e.message}"
end

def plain(o)
  puts t { o.pub }, t { o.priv }, t { o.prot }, t { o.pcm }
  puts t { o.ext_pub }, t { o.ext_priv }, t { o.ext_prot }
end

def literal(o)
  puts t { o.public_send(:pub) }, t { o.public_send(:priv) }, t { o.public_send(:prot) }, t { o.public_send(:pcm) }
  puts t { o.public_send(:ext_pub) }, t { o.public_send(:ext_priv) }, t { o.public_send(:ext_prot) }
end

def named(o, m) = t { o.public_send(m) }
def sent(o, m) = o.send(m)
def splat(o, *a, **k) = t { o.public_send(:args, *a, **k) }
def answers(o, m) = [o.respond_to?(m), o.respond_to?(m, true)]
def mod(o) = t { o.mod_priv }

[Base, Sub].each do |k|
  puts k
  plain(k)
  literal(k)
  %i[pub priv prot pcm ext_pub ext_priv ext_prot].each do |m|
    puts "#{m} #{named(k, m)} #{sent(k, m)} #{answers(k, m)}"
  end
  puts splat(k, 1, k: 2)
  puts k.own, Base.peer(k)
end
puts mod(Mod)

# the receiver and the arguments of the refusal
$refused_log = []
def refused_eff(v)
  $refused_log << v
  v
end
def refused(o)
  o.args(1)
rescue NoMethodError => e
  p e.receiver, e.name, e.args
end
def refused_kw(o)
  o.args(refused_eff(1), k: refused_eff(2))
rescue NoMethodError => e
  p [e.receiver, e.name, e.args]
end
def refused_splat(o, *a)
  o.args(*a)
rescue NoMethodError => e
  p [e.receiver, e.name, e.args]
end
def refused_splat_kw(o, *a, **kw)
  o.args(*a, **kw)
rescue NoMethodError => e
  p [e.receiver, e.name, e.args]
end
refused(Base)
refused_kw(Base)
p $refused_log
refused_splat(Base, 1, 2)
refused_splat(Base)
refused_splat_kw(Base, 1, k: 2)
refused_splat_kw(Base, 1)

# a capture called at once
$cap_log = []
def cap_eff(tag)
  $cap_log << tag
  tag
end
def cap_priv(o) = (o.public_method(:priv).call rescue "#{$!.class}: #{$!.message}")
def cap_prot(o) = (o.public_method(:prot).call rescue "#{$!.class}: #{$!.message}")
def cap_pub(o) = o.public_method(:ext_pub).call
def cap_any(o) = o.method(:priv).call
def cap_args_eff(o, tag) = (o.public_method(:args).call(cap_eff(tag)) rescue "#{$!.class}: #{$!.message}")
def cap_kw_eff(o, tag) = (o.public_method(:args).call(cap_eff(tag), k: cap_eff(10)) rescue "#{$!.class}: #{$!.message}")
def cap_prot_eff(o, tag) = (o.public_method(:prot).call(cap_eff(tag)) rescue "#{$!.class}: #{$!.message}")
def cap_blk_eff(o, tag) = (o.public_method(:priv).call(&(cap_eff(tag); proc {})) rescue "#{$!.class}: #{$!.message}")
puts cap_priv(Base), cap_priv(Sub), cap_prot(Base), cap_pub(Sub), cap_any(Base)
class ArgsOpen < Base; public_class_method :args; end
puts cap_args_eff(Base, 1), cap_args_eff(ArgsOpen, 2)
puts cap_kw_eff(Base, 3), cap_kw_eff(ArgsOpen, 4)
puts cap_prot_eff(Base, 5), cap_blk_eff(Base, 6), cap_blk_eff(Sub, 7)
p $cap_log

# a value that is a class or an instance
class Inst
  def pub = 10
  def priv = 11
  private def pcm = 12
end
def either(o) = [t { o.pub }, t { o.priv }, t { o.public_send(:pcm) }]
puts either(Base), either(Sub), either(Inst.new)

# a word counts from where its body runs: one after the call, in a subclass
class Early
  def self.word = 13
end
class EarlySub < Early; end
def early(o) = o.word
p early(Early), early(EarlySub)
class EarlySub
  private_class_method :word
end
p t { early(Early) }, t { EarlySub.word }

# a word that repeats what the class inherits makes no entry: a later one of the parent's reaches it
class Top
  def self.again = 14
  def self.redone = 15
  def self.kept = 16
  private_class_method :again, :redone
end
class Repeats < Top
  private_class_method :again, :redone, :kept
end
class Top
  public_class_method :again
  def self.redone = 17
  public_class_method :kept
end
def again(o) = o.again
def redone(o) = o.redone
def kept(o) = o.kept
p t { again(Repeats) }, t { redone(Repeats) }, t { kept(Repeats) }, t { kept(Top) }

# an undef below a private one
module Hid
  private def hid = 18
end
class Shows
  extend Hid
end
class Undoes < Shows
  class << self
    undef_method :hid
  end
end
def hid(o) = o.hid
puts t { hid(Shows) }, t { hid(Undoes) }

# a subclass's own public word, with a later def of the parent's
class Early; class << self; def x(a = 0) = [:early, a]; private :x; end; end
class Opened < Early; class << self; public :x; end; end
def captured(k) = k.public_method(:x).call
p((captured(Opened) rescue $!.message))
class Early; def self.x(a = 0) = [:late, a]; end

# classes no call reaches, beside one whose own def is private
class Open; def self.y = 1; class << self; public :y; end; end
class Shut < Open; class << self; private; def y = 2; end; end
def ask_y(k) = k.y
p((ask_y(Shut) rescue $!.message))
class Other; def self.y = 1; class << self; private :y; end; end
class Wide < Other; public_class_method :y; end

# a singleton prepend ahead of a private class method
module PrepPub; def pm = :prep_pub; end
module PrepPriv; private def pm = :prep_priv; end
module PrepOther; def pm_other = :other; end
module PrepExt; prepend PrepPub; private def pm = :prep_ext; end
class PrepHost; class << self; prepend PrepPub; private; def pm = :host; end; end
class PrepPrivHost; class << self; prepend PrepPriv; def pm = :host; end; end
class PrepMissHost; class << self; prepend PrepOther; private; def pm = :host; end; end
class PrepExtHost; extend PrepExt; end
class PrepSub < PrepHost; private_class_method :pm; end
def ask_pm(k) = t { k.pm }
p ask_pm(PrepHost), ask_pm(PrepPrivHost), ask_pm(PrepMissHost), ask_pm(PrepExtHost), ask_pm(PrepSub)

# a definite visibility change after a conditional one
class CondOpen
  def self.cv = :cond_open
  private_class_method :cv
  private_class_method :cv if ARGV.empty?
  public_class_method :cv
end
class CondShut
  def self.cv = :cond_shut
  public_class_method :cv if ARGV.empty?
  private_class_method :cv
end
class CondMaybe
  def self.cv = :cond_maybe
  private_class_method :cv
  public_class_method :cv if ARGV.empty?
end
def ask_cv(k) = t { k.cv }
p ask_cv(CondOpen), ask_cv(CondShut), ask_cv(CondMaybe)

# public_method(:m).call(arg) with a &b candidate (CLS_LOWER_PROC) and on a class or module lacking the method
class CapProcBase
  def self.cp(*a, **kw, &b) = [:cp, a, kw, b ? b.call : nil]
  private_class_method :cp
end
class CapProcOpen < CapProcBase; public_class_method :cp; end
class CapEmpty; end
module CapEmptyMod; end
class CapPubOnly; def self.po(a) = [:po, a]; end
$cp_log = []
def cp_eff(v); $cp_log << v; v; end
def call_cp(k, tag)
  k.public_method(:cp).call(cp_eff(tag))
rescue NameError => e
  [e.class, e.message, e.receiver, e.name]
end
def call_po(k, tag)
  k.public_method(:po).call(cp_eff(tag))
rescue NameError => e
  [e.class, e.message, e.receiver, e.name]
end
p call_cp(CapProcBase, 1), call_cp(CapProcOpen, 2), call_cp(CapEmpty, 3), call_cp(CapEmptyMod, 4)
p call_po(CapPubOnly, 5), call_po(CapEmpty, 6)
p $cp_log

# a singleton-prepended protected method ahead of an own public class method
module PrepProt; protected def pp = :prep_prot; end
class PrepProtOverPub
  class << self
    prepend PrepProt
    def pp = :own_pub
    def peer(o) = o.pp
  end
end
class PrepProtSub < PrepProtOverPub; end
class CapPubPuts; def self.puts(*a) = [:pub_puts, a]; end
def ask_pp(k) = t { k.pp }
def cap_pp(k, tag) = (k.public_method(:pp).call(cp_eff(tag)) rescue "#{$!.class}: #{$!.message}")
def cap_puts(k, tag) = (k.public_method(:puts).call(cp_eff(tag)) rescue "#{$!.class}: #{$!.message}")
p ask_pp(PrepProtOverPub), ask_pp(PrepProtSub)
p PrepProtOverPub.peer(PrepProtOverPub), PrepProtOverPub.peer(PrepProtSub)
p cap_pp(PrepProtOverPub, 7), cap_pp(CapEmpty, 8)
p cap_puts(CapPubPuts, 9), cap_puts(CapEmpty, 10), $cp_log

# Each argument of a refused call reaches NoMethodError#args, however many are boxed
class CapArgsShut
  def self.f(*) = 0
  private_class_method :f
end
class CapArgsOpen
  def self.f(*) = 1
end
def refused_args(k, i)
  k.f((i..i + 1), (i + 2..i + 3), "s#{i}", (i + 4..i + 5))
rescue NoMethodError => e
  e.args
end
p refused_args(CapArgsShut, 7)
p refused_args(CapArgsOpen, 7)
