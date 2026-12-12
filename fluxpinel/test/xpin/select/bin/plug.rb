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
p Host.run(plugin("count"))
p Host.where
puts Words.join(%w[a b])
p Counter.made

# One line with a require that spinel resolves when it compiles and a
# require of a path that the program makes when it runs. `__dir__` of
# the second one is the directory of this file when the program runs.
def feature(dir) = File.join(dir, "../lib/counter")
require_relative "../lib/words"; p require(feature(__dir__))
