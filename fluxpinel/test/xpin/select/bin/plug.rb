# A program with places that spinel refuses: a load of a path that the
# program makes when it runs, at the top level, in a method of this file
# and in lib/deep.rb. With `xpin compile --select`, the interpreter runs
# the files of plugins/, and spinel compiles the rest.
require_relative "../lib/counter"
require_relative "../lib/host"
require_relative "../lib/words"

def plugin(name) = File.join(__dir__, "../plugins", "#{name}.rb")

def twice(name)
  load plugin(name)
  load(plugin(name)) ? :loaded : :not
end

p [__FILE__, File.basename(__dir__), File.exist?(File.join(__dir__, "plug.rb"))]
ARGV.each { |name| p load(plugin(name)) }
p twice("count")
p [load(plugin("sum")), load(plugin("count"))]
p Host.run(plugin("count"))
p Host.where
puts Words.join(%w[a b])
p Counter.made
