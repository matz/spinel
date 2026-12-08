# A require whose path only the run knows, in a file placed at a require in
# a branch, runs where that file is loaded: it may load another file of the
# same branch ahead of that file's literal require.
require_relative "load_open_require_in_placed_file_lib/other"
class Base; end
if [1].size > 0
  require_relative "load_open_require_in_placed_file_lib/h"
  p Base.respond_to?(:hi)
  require_relative "load_open_require_in_placed_file_lib/f"
else
  require_relative "load_open_require_in_placed_file_lib/f"
end
p Base.hi
p OTHER
