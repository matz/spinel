# A class body's `class << e` where e runs a statement before self: refused as at the top level, not skipped. (CRuby prints x and 1.)
class Box
  class << (puts "x"; self)
    def first = 1
  end
end
p Box.first
