# A visibility word a module gets after an `extend` (in a later reopening) applies from there on, not to the
# calls before it; and another class's conditional word of the same name leaves a module's own word as written.
module Hidden
  def hid = 1
end
class Plain; end
o = Plain.new
o.extend(Hidden)
p o.respond_to?(:hid)
p o.public_methods(false).include?(:hid)
p o.hid
module Hidden
  private :hid
end
p o.respond_to?(:hid)
p o.public_methods(false).include?(:hid)

module Guarded
  def grd = 1
end
g = Plain.new
g.extend(Guarded)
p g.grd
module Guarded
  protected :grd
end
p g.respond_to?(:grd)
p g.protected_methods(false).include?(:grd)

module Shown
  def shw = 1
  private :shw
end
s = Plain.new
s.extend(Shown)
p s.respond_to?(:shw)
p s.private_methods(false).include?(:shw)
module Shown
  public :shw
end
p s.respond_to?(:shw)
p s.shw
p s.public_methods(false).include?(:shw)

module Shut
  def both = 1
  private :both
end
class Own
  def both = 2
end
class Other
  def both = 3
  private :both if ARGV.size > 0
end
w = Own.new
w.extend(Shut)
p w.public_methods(false).include?(:both)
p Other.new.respond_to?(:both)
