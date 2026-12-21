require "stringio"
# both hooks come from the module, and the class's copy would run only one
module M; def initialize_dup(o); super; @c = 1; end; def initialize_copy(o); super; @k = 2; end; end
class N < StringIO; include M; end
p N.new(+"a").dup.read
