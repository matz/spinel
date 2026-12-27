# What an undefined builtin method raises, and which methods a class has of its own
def t(l)
  r = begin; yield; rescue StandardError, NotImplementedError => e; [e.class, e.message, (e.args rescue nil), (e.is_a?(NameError) && !e.is_a?(NoMethodError) ? e.local_variables : nil), e.backtrace_locations&.first(2)&.map(&:label)]; end
  puts "#{l} #{r.inspect}"
end
class << Marshal; undef_method :dump; end
def md(*a) = Marshal.dump(*a)
t("1a") { md(1, 2) }
class Aa; class << self; undef_method :puts, :binding, :require, :load, :require_relative, :__dir__, :format; end
  def self.a(x) = (loc = 1; puts)
  def self.b(x) = (loc = 1; puts x, 2)
  def self.c = (loc = 1; binding)
  def self.d = require("set")
  def self.e = load("x")
  def self.f = require_relative("x")
  def self.g = __dir__
  def self.h = (q = 1; r = 2; format)
end
t("2a") { Aa.a(1) }
t("2a2") { Aa.b(3) }
t("2b") { Aa.c }
t("2c") { Aa.d }
t("2d") { Aa.e }
t("2e") { Aa.f }
t("2f") { Aa.g }
t("2h") { Aa.h }
class Bb; undef_method :binding, :require, :load, :__dir__, :require_relative
  def c = (loc = 1; binding)
  def d = require("set")
  def e = load("x")
  def g = __dir__
end
t("2i") { Bb.new.c }
t("2j") { Bb.new.d }
t("2k") { Bb.new.e }
t("2l") { Bb.new.g }
class St < Time; end
t("4") { St.singleton_class.send(:undef_method, :_load); :ok }
class Class; undef_method :new; end
t("3") { class << Struct; undef_method :new; end; :ok }
t("3b") { class << String; undef_method :new; end; :ok }
p((class << Object; undef_method :new; end rescue $!.message))
p((class << Integer; undef_method :new; end rescue $!.message))
