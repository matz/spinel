# The value of a super into a prepended module's initialize of a reopened
# builtin, read where the C function of that initialize answers nothing.
module Sized; def initialize(d = 3, **kw) = super; end
module Outer; def initialize(d = nil, **kw) = u = (super); end
Hash.prepend(Sized)
Hash.prepend(Outer)
p Hash.new[:a]
p Hash.new(5)[:b]
