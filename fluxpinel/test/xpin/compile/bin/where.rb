# What the binary with the interpreter reads: each path is in the binary
# (/@fluxpinel), and no directory of the machine of the build is on the
# load path.
require_relative "../lib/greet"
require "set"

raise unless Thread.current.group.equal?(ThreadGroup::Default)
p __dir__
p $LOAD_PATH.reject { |d| d.start_with?("/@fluxpinel/") }
p $LOADED_FEATURES.reject { |f| f.start_with?("/@fluxpinel/") }
p eval("Greet.hello(Set.new([1, 1]).size)")

require "shellwords"
autoload :OtherShell, "shellwords"
raise if autoload?(:OtherShell)

# A path that the program gets when it runs names a file of the machine.
# The binary reads that file at each run.
ARGV.each { |path| load path }

require "delegate"
class Store
  def hash(site) = site
end
raise unless SimpleDelegator.new(Store.new).hash(3) == 3
