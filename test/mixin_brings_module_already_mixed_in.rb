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
# the word under a condition
class B7
  def t = [:B]
  prepend A
  prepend P if ARGV.empty?
end
p B7.new.t, B7.ancestors.first(3)
class B8
  def t = [:B]
  prepend A
  prepend P if ARGV.size > 5
end
p B8.new.t, B8.ancestors.first(2)
# two modules prepended in one word
module D
  def t = [:D] + super
end
module Q
  prepend A, D
  def t = [:Q] + super
end
class B9
  def t = [:B]
  prepend A
  prepend Q
end
p B9.new.t, B9.ancestors.first(4)
# the other order needs no change
class B6
  def t = [:B]
  prepend P
  prepend A
end
p B6.new.t
