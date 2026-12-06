# A require whose path only the run knows may load a file ahead of a literal
# require of it in the same top-level statement: the file is not placed at the
# literal require, and the code between the two sees what it defines.
require_relative "load_open_require_ahead_in_same_statement_lib/other"
class Base; end
if [1].size > 0
  require ENV.fetch("SPINEL_TEST_NO_SUCH_PATH", File.expand_path("load_open_require_ahead_in_same_statement_lib/ext.rb", __dir__))
  p Base.respond_to?(:hi) ? Base.hi : :none
  require_relative "load_open_require_ahead_in_same_statement_lib/ext"
  p Base.hi
else
  require_relative "load_open_require_ahead_in_same_statement_lib/ext"
  p Base.hi
end
p OTHER
