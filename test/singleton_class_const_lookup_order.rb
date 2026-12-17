# A singleton class's own constants come before those of the modules it
# extends, a later extend's before an earlier one's, and a prepended module's
# before all of them, also for a name an `include` reads.
module Extended
  module Own; end
  module Late; end
end
module Later
  module Late
    LATE = :later
  end
end
module Left
  module Pair
    PAIR = :left
  end
end
module Right
  module Pair; end
end
module Front
  module Before
    BEFORE = :front
  end
end
class Object
  extend Extended
  extend Later
  extend Left, Right
  extend Extended       # already there: it stays where it is
  class << self
    module Own
      OWN = :own
    end
    module Before; end
    prepend Front
  end
end

class Reader
  class << self
    include Own
    include Late
    include Pair
    include Before
    def own = OWN
    def late = LATE
    def pair = PAIR
    def before = BEFORE
  end
end
p Reader.own, Reader.late, Reader.pair, Reader.before
