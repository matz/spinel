# Ordering, method_missing, private visibility, and Method captures with
# conditional requires: a conditional require before a later unconditional def,
# before the entry opens the class, falling through to method_missing, and with
# private defs and method(:name) captures.
def err(e = $!) = e.is_a?(NameError) ? [e.class, e.name] : e.class

if ARGV.size > 0
  require_relative "cond_require_order_absent_lib"
end

class CondOrderFirst; end
class CondOrderEarly; end

p((CondOrderFirst.new.m rescue err))
p((CondOrderEarly.new.m rescue err))

class CondOrderEarly
  def m = :later_main
end
p CondOrderEarly.new.m

class CondOrderMM
  def method_missing(name, *args) = [:mm, name]
end
class CondOrderPriv
  def ask_absent = (absent_priv rescue err)
  def ask_loaded = (loaded_priv rescue err)
end
class CondOrderCap; end

if ARGV.size == 0
  require_relative "cond_require_order_loaded_lib"
end

p CondOrderMM.new.absent_mm
p CondOrderMM.new.loaded_mm

pr = CondOrderPriv.new
p((pr.absent_priv rescue err))
p pr.ask_absent
p pr.respond_to?(:absent_priv)
p pr.respond_to?(:absent_priv, true)
p((pr.loaded_priv rescue err))
p pr.ask_loaded
p pr.respond_to?(:loaded_priv)
p pr.respond_to?(:loaded_priv, true)

p((CondOrderCap.new.method(:absent_cap).call(5) rescue err))
p((CondOrderCap.new.method(:loaded_cap).call(5) rescue err))
