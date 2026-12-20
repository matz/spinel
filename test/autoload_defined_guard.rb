# A file an autoload loads ends with `require_relative "stamp" unless
# defined?(AdgKit::Stamp)`. It loads after the library has registered the
# autoload of AdgKit::Stamp, so the constant is defined there and the
# require never runs: stamp.rb (and the date library it requires) still
# load at the autoload's own place.
$LOAD_PATH.unshift File.join(__dir__, "autoload_defined_guard")
require "adg_kit"
puts AdgKit::Stamp.year
