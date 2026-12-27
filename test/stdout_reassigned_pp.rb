# pp without `require "pp"` writes through a reassigned $stdout, as CRuby's
# does: the pp package's pp writes to $stdout
require "stringio"
io = StringIO.new
$stdout = io
pp [1, 2]
$stdout = STDOUT
p io.string
