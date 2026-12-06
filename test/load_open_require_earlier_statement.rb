# A require whose path only the run knows, in a top-level statement ahead of
# the statement holding a file's literal requires (the branches of an `if`),
# may load that file first: the file is left unplaced, and the code between
# sees what it defines.
require_relative "load_open_require_earlier_statement_lib/other"
class Base; end
require ENV.fetch("SPINEL_TEST_NO_SUCH_PATH", File.expand_path("load_open_require_earlier_statement_lib/ext.rb", __dir__))
p Base.respond_to?(:hi) ? Base.hi : :none
if [1].size > 0
  require_relative "load_open_require_earlier_statement_lib/ext"
else
  require_relative "load_open_require_earlier_statement_lib/ext"
end
p Base.hi
p OTHER
