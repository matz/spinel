# spinel: not-cruby -- CRuby sets each constant (with a warning where it is one already); Spinel raises NotImplementedError
# A const_set of a computed name that is a constant already, or that the program reads by its name
# where the read could find it, raises; the same name in a class no such read looks in is set.
class Out; end
Shade = 1
module Reg
  Fixed = 5
  class Inner; def look = Shade; end
  def self.add(n, v) = const_set(n, v)
  def self.lit = const_defined?(:Lit)
  def self.dfn = defined?(Dfn)
end
module Other; end
def nm(s) = s + ""
def t(l)
  p [l, yield]
rescue NotImplementedError, NameError => e
  puts "#{l}: #{e.class} #{e.message}"
end
t("fixed") { Reg.add(nm("Fixed"), 6) }
t("inner") { Reg.add(nm("Inner"), 6) }
t("shade") { Reg.add(nm("Shade"), 6) }
t("lit") { Reg.add(nm("Lit"), 6) }
t("dfn") { Reg.add(nm("Dfn"), 6) }
t("path") { Reg.add(nm("Spelled"), 6) }
t("string") { Reg.add(nm("String"), 6) }
t("obj string") { Object.const_set(nm("String"), 6) }
t("obj out") { Object.const_set(nm("Out"), 6) }
t("obj thread") { Object.const_set(nm("Thread"), 6) }
t("float") { Float.const_set(nm("DIG"), 6) }
t("float new") { Float.const_set(nm("Digx"), 6) }
t("other shade") { Other.const_set(nm("Shade"), 7) }
p Other.const_get(nm("Shade")), Reg.const_get(nm("Shade")), Reg.const_get(nm("Fixed"))
t("other fixed") { Other.const_set(nm("Fixed"), 8) }
t("other2") { Other.const_set(nm("Out"), 9) }
p Other.const_get(nm("Out")), Object.const_get(nm("Out")), Float.const_get(nm("Digx"))
t("pathget") { Object.const_get(nm("Other::Shade")) }
p Reg.lit, Reg.dfn, Other.constants.sort
t("spelled") { Reg::Spelled }
# (a read a mixed-in module, an evaluated text or a singleton class's ancestors could answer)
Alpha = 0
Beta = 0
Gamma = 0
Delta = 0
module Mixed; end
module Late; end
module Ext; end
module Text
  class_eval "def self.x = Beta"
  %w[y z].each { |n| class_eval "def self.#{n} = Beta" }
end
class User; include Mixed; def x = Alpha; end
class UserLate; def x = Alpha; end
UserLate.include(Late)
class Single
  class << self
    def x = Gamma
  end
end
Single.extend(Ext)
def top = Delta
t("mixed") { Mixed.const_set(nm("Alpha"), 1) }
t("late") { Late.const_set(nm("Alpha"), 1) }
t("text") { Text.const_set(nm("Beta"), 1) }
t("ext") { Ext.const_set(nm("Gamma"), 1) }
t("kernel") { Kernel.const_set(nm("Delta"), 1) }
t("free") { Other.const_set(nm("Alpha"), 1) }
p User.new.x, UserLate.new.x, Text.x, Text.y, Text.z, Single.x, top, Other.const_get(nm("Alpha"))
