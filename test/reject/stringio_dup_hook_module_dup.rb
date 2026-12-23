require "stringio"
# the module's super was rewritten for the module, so the class's initialize_copy would be skipped
module M; def initialize_dup(o); super; end; end
class N < StringIO; include M; def initialize_copy(o); super; @copied = true; end; attr_reader :copied; end
p N.new(+"a").dup.copied
