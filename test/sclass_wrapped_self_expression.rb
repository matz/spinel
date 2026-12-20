# `class << e` where e is self or a constant in parentheses or a plain
# begin opens the same singleton class as `class << self` / `class << K`.
class Box
  class << (begin; self; end)
    def first = 1
  end
  class << (begin; self; ensure; nil; end)
    def second = 2
  end
  class << ((self))
    def third = 3
  end
end
p Box.first
p Box.second
p Box.third

class Crate; end
class << (begin; Crate; end)
  def made = :crate
end
p Crate.made

class Thread
  class << (begin; self; end)
    def start = :custom
  end
end
p Thread.start
