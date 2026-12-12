# A script that uses the constant in the statement after the one that
# registers it: the file loads before that statement, not at the end of the
# script, and what stands between the two runs first.
autoload :AuarThing, File.join(__dir__, "autoload_use_after_register", "thing")
p AuarThing.new.v

autoload :AuarLater, File.join(__dir__, "autoload_use_after_register", "later")
$auar = [:before]
puts "between"
p AuarLater::SEEN
p AuarLater.name

module AuarNs
  autoload :Inner, File.join(__dir__, "autoload_use_after_register", "inner")
  WIDTH = 3
  p Inner.width
end
