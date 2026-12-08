# A NilClass method named by an alias answers nil in a value that may be an
# Integer or a String, as the method's own name does; the own table holds
# the def by its own name only
class NilClass
  def zork = "nil-zork"
  alias blip zork
  alias_method :blap, :zork
end
class Object
  def oz = "obj-oz"
  alias ob oz
end
i = ARGV.empty? ? nil : 5
s = ARGV.empty? ? nil : "s"
p i.blip, i.blap, i.zork, s.blip, s.blap
p i.ob, s.ob
j = ARGV.empty? ? 5 : nil
p((j.blip rescue $!.class), j.ob)
class NilClass
  alias gone zork
  alias hidden zork
  alias closed zork
  remove_method :gone
  undef_method :hidden
  private :closed
end
k = ARGV.empty? ? nil : 5
p((k.gone rescue $!.class), (k.hidden rescue $!.class), (k.closed rescue $!.class))
