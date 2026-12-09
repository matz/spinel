# Dynamic class-value (and boxed) respond_to? when the only class-side override
# returns a non-Boolean scalar (Integer): result widens/boxes so classes without
# an override still take the builtin fallback instead of raising NoMethodError,
# and literal method names preserve site-aware presence.

class AInt
  def self.respond_to?(m, include_all = false)
    7
  end
end

class BEmpty
  def self.secret; :shh; end
  private_class_method :secret
end

kb = (ARGV.size == 999 ? AInt : BEmpty)
ka = (ARGV.size == 999 ? BEmpty : AInt)
ki = (ARGV.size == 999 ? AInt : Integer)
ks = (ARGV.size == 999 ? AInt : String)
dyn_m = (ARGV.size == 999 ? :nope : :new)

r_before = kb.respond_to?(:later)
r_before_str = kb.respond_to?("later")
r_before_a = ka.respond_to?(:later)

def BEmpty.later; 99; end

r_after = kb.respond_to?(:later)
r_after_str = kb.respond_to?("later")
r_after_a = ka.respond_to?(:later)

p [
  kb.respond_to?(:new),
  ka.respond_to?(:new),
  ki.respond_to?(:new),
  ks.respond_to?(:new),
  kb.respond_to?(dyn_m),
  ka.respond_to?(dyn_m),
  kb.respond_to?(:secret),
  kb.respond_to?(:secret, true),
  (if kb.respond_to?(:new); :yes; else :no; end),
  (if ka.respond_to?(:new); :yes; else :no; end),
  r_before, r_before_str, r_before_a,
  r_after, r_after_str, r_after_a,
  [BEmpty, 1][0].respond_to?(:new),
  [AInt, 1][0].respond_to?(:new),
]
