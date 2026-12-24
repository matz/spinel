# An irb in a build with no `make libs`, as the require of --irb sees it:
# it parses with prism, which is not there.
$LOAD_PATH.clear
require "prism"
