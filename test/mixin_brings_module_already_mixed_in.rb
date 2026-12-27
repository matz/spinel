# A module that prepends another comes with it in front. Where the class has
# that one already, CRuby puts the module right behind it.
module A
  def t = [:A] + (defined?(super) ? super : [])
end
module C
  def t = [:C] + super
end
module P
  prepend A
  def t = [:P] + (defined?(super) ? super : [])
end

class B1
  def t = [:B]
  prepend A
  prepend P
end
p B1.new.t, B1.ancestors.first(3)
class B2
  def t = [:B]
  prepend A
  prepend C
  prepend P
end
p B2.new.t, B2.ancestors.first(4)
class B3
  include A
  def other = 1
  include C
  include P
end
p B3.new.t, B3.ancestors.first(4)
class B4; include P, A; end
p B4.new.t, B4.ancestors.first(3)
class B5
  extend A
  extend P
end
p B5.t
# the other order needs no change
class B6
  def t = [:B]
  prepend P
  prepend A
end
p B6.new.t
