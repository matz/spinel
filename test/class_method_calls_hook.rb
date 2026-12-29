# A call on self in a class method that no method answers reaches the class's own method_missing
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue NameError => e
  puts "#{n}: #{e.class}: #{e.message}"
end
class K
  def self.method_missing(n, *a, &b) = [self, n, a, b ? b.call : nil]
  def self.bare = zzz
  def self.args = zzz(1, "x")
  def self.slf = self.zzz
  def self.slf_args = self.zzz(2)
  def self.blk = zzz { 5 }
  def self.in_block = [1, 2].map { |x| zzz(x) }
  def self.kw = zzz(a: 1)
  def self.nested = other(yyy)
  def self.cond(c) = c ? zzz : 0
  class << self
    def sc = zzz
  end
end
t("bare") { K.bare }
t("args") { K.args }
t("self") { K.slf }
t("self args") { K.slf_args }
t("block") { K.blk }
t("in block") { K.in_block }
t("kw") { K.kw }
t("nested") { K.nested }
t("cond") { K.cond(true) }
t("class << self") { K.sc }
# the hook comes after the method
class After
  def self.h = zzz
  def self.method_missing(n, *a) = "after #{n}"
end
t("after") { After.h }
# a subclass runs the inherited method
class P
  def self.method_missing(n, *a) = "P #{n} #{name}"
  def self.h = zzz
end
class Q < P; end
class R < P
  def self.method_missing(n, *a) = "R #{n}"
end
t("sub") { Q.h }
t("sub own hook") { R.h }
# a hook that hands the rest on
class S
  def self.method_missing(n, *a)
    n.start_with?("z") ? "S #{n}" : super
  end
  def self.respond_to_missing?(n, p = false) = n.start_with?("z") || super
  def self.h = zzz
  def self.g = yyy
  def self.g1 = yyy(1)
  def self.g2 = self.yyy
end
t("super hit") { S.h }
t("super miss") { S.g }
t("super miss args") { S.g1 }
t("super miss self") { S.g2 }
# a module's
module M
  def self.method_missing(n, *a) = "M #{n}"
  def self.h = zzz
end
t("module") { M.h }
# names that start with underscores
class U
  def self.method_missing(n, *a) = "U #{n} #{a}"
  def self.a = __zzz
  def self.b = self.__zzz
  def self.c = __zzz(1)
  def self.d = _zzz
end
t("underscores") { [U.a, U.b, U.c, U.d] }
