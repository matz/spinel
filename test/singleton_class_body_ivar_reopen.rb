# A singleton class body's ivar is one slot however the class is reached: reopened in another file, reopened
# through an alias of its name, or named by `class << Const` in another class's body.
class Counter
  class << self
    @n ||= 0
    p @n += 1
  end
end
require_relative "fixtures/sg_reopen/more"
class Tally
  class << self
    p @n += 1
  end
end
class Other
  class << self
    @n = 1
    p @n
  end
end
class Host
  class << Other
    p @n
    @n = 2
  end
  p @n
end
class Other
  class << self
    p @n
  end
end
module M
  class C; end
  class << C
    @v = :in_m
  end
  class C
    class << self
      p @v
    end
  end
end
module A
  class B; end
end
class << A::B
  @w = 7
end
module Q
  R = A::B
  class << R
    p @w += 1
  end
end
