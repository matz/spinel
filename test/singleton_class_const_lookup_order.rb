# An `include` in a singleton class's body whose name several ancestors hold:
# the singleton class's own constant, those of the modules it extends or
# prepends, and those of the modules these include. Each read finds the
# constant of the module CRuby takes.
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

# a module an extended one includes stays below it when extended later
module Shared
  module Choice; end
end
module Choosing
  include Shared
  module Choice
    CHOICE = :choosing
  end
end
class Host
  extend Choosing
  extend Shared
end
class HostReader < Host
  class << self
    include Choice
    def choice = CHOICE
  end
end
p HostReader.choice

# a module two extended ones include comes after both
module Plainer
  include Shared
end
class Host2
  extend Choosing
  extend Plainer
end
class Host2Reader < Host2
  class << self
    include Choice
    def choice = CHOICE
  end
end
p Host2Reader.choice

# an argument already extended does not move the next one back
module Added
  module Choice
    ADDED = :added
  end
end
class Host3
  extend Shared
  extend Shared, Added
end
class Host3Reader < Host3
  class << self
    include Choice
    def choice = ADDED
  end
end
p Host3Reader.choice

# the later of two includes comes first
module Both
  include Shared
  include Added
end
class Host4
  extend Both
end
class Host4Reader < Host4
  class << self
    include Choice
    def choice = ADDED
  end
end
p Host4Reader.choice
