# A constant set to a second class after the first one took an extend:
# the label tests the second class, which does not have the module.
$VERBOSE = nil
module M; end
K = Class.new
K.extend(M)
K = Class.new
p(case K when M then 1 else 2 end)

# a `class` header, then a write in a block
module M2; end
class K2; end
K2.extend(M2)
1.times { K2 = Class.new }
p(case K2 when M2 then 1 else 2 end)
