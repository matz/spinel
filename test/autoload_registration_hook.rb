# A library registers its files with autoload in its module body. One of
# its methods is a method_missing that reaches any constant (const_get), so
# any call may reach a registered name; the autoload registrations
# themselves run Module#autoload, which reaches none, so each file's load
# still stands after the module body at the file's top level.
$LOAD_PATH.unshift File.join(__dir__, "autoload_registration_hook")
require "arh_kit"
puts ArhKit::Clock.new.year
puts ArhKit::Link.new.host
