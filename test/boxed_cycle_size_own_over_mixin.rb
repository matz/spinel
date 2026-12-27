# A class's own size comes before that of a module it includes, however often
# the module's is written or whenever it is mixed in; a prepended one's wins.
module Twice; def size = 1; def size = 2; end
module Late; def size = 9; end
module Front; def size = 8; end
class Own; include Enumerable; include Twice; def each; yield 1; end; def size = 3; end
class Below < Own; end
class Prepended; include Enumerable; prepend Front; def each; yield 1; end; def size = 3; end
def boxed(x) = [x, 1][0]
p boxed(Own.new).cycle(2).size, boxed(Below.new).cycle(2).size, boxed(Prepended.new).cycle(2).size
class Plain; include Enumerable; def each; yield 1; end; def size = 5; end
o = boxed(Plain.new)
p o.cycle(2).size
Plain.include(Late)
p o.cycle(2).size
