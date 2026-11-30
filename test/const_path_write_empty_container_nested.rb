# `Outer::NAME = Array.new` (or `[]`, `{}`) written as a statement of a
# nested class body, the container filled through the path elsewhere: the
# constant takes the element types the stores give it, as the same write at
# the module's own level does. It was refused as an unsupported constant
# path write, the slot left untyped.
module Reg
  class Core
    Reg::CONTEXT = Array.new
    Reg::NAMES = []
    Reg::TABLE = {}

    def fill
      Reg::CONTEXT << "ctx"
      Reg::NAMES << :core
      Reg::TABLE[:core] = 1
    end
  end
end
Reg::Core.new.fill
Reg::CONTEXT << "more"
p Reg::CONTEXT, Reg::NAMES, Reg::TABLE
p Reg::CONTEXT.size, Reg::TABLE[:core]

# ...and read by its plain name inside the owner, as the owner's own method does
module Reg
  class Core
    Reg::LINES = Array.new
  end
  def self.add(l) = LINES << l
end
Reg.add("one")
Reg::LINES << "two"
p Reg::LINES

# a path's write of another value keeps its own emission (an Integer that
# may be nil into an Integer slot is the receiver test's case)
module Reg
  class Core
    Reg::PICK = [3, 1, 2].sort.first
  end
end
p Reg::PICK
