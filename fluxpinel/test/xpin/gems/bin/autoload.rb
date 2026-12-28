# A program with a gem whose literal autoload file is loaded first by
# require_relative, and a gem that reads its own place: the binary keeps
# the interpreter, and the gems in the table of the binary.
require "autoloadgem"
require "datagem"

puts Autoloadgem::Server.value
