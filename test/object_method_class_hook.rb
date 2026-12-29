# A call on self in a method of Object's, run on a class: the class's own method_missing takes it
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue NameError => e
  puts "#{n}: #{e.class}: #{e.message}"
end
class Object
  def bare = zzz
  def args = zzz(1, "x")
  def slf = self.zzz
  def blk = zzz { 5 }
  def each_one = [1, 2].map { |x| zzz(x) }
end
module Kernel
  def kern = zzz
end
class K
  def self.method_missing(n, *a, &b) = ["K", n, a, b ? b.call : nil]
end
class L < K; end
class M < K
  def self.method_missing(n, *a, &b) = ["M", n, a]
end
class Own < K
  def self.zzz(*a) = "own zzz"
end
module Mod
  def self.method_missing(n, *a, &b) = ["Mod", n, a]
end
class Inst
  def method_missing(n, *a, &b) = ["inst", n, a]
end
class None; end
class Sup
  def self.method_missing(n, *a) = n == :other ? 1 : super
end
[K, L, M, Mod].each do |k|
  t("#{k} each") { k.bare }
end
t("K") { K.bare }
t("K args") { K.args }
t("K self") { K.slf }
t("K block") { K.blk }
t("K in block") { K.each_one }
t("K kernel") { K.kern }
t("L") { L.bare }
t("M") { M.args }
t("Mod") { Mod.bare }
t("inst") { Inst.new.bare }
t("inst args") { Inst.new.args }
t("None") { None.bare }
t("None.new") { None.new.bare }
t("Sup") { Sup.bare }
t("Sup args") { Sup.args }
t("5") { 5.bare }
class Object
  def under = [__zzz, self.__zzz, __zzz(1)]
end
t("underscores") { K.under }
t("instance underscores") { Inst.new.under }
