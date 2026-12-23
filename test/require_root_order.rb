# `require "x"` takes a later root's x.rb over an earlier root's x/x.rb, the
# form CRuby has no lookup for.
$LOAD_PATH << File.join(__dir__, "require_root_order", "dir")
$LOAD_PATH << File.join(__dir__, "require_root_order", "file")

require "reqroot_thing"

puts REQROOT_FROM
