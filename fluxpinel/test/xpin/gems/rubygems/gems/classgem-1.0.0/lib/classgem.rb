# A gem with classes of an autoload of a path of the run. The interpreter
# alone has such a class, and the compiled part does not use it:
# `xpin compile --select` has no choice for a program that reads Base or
# Point in a file that spinel compiles.
module Classgem
  dir = File.expand_path("classgem", __dir__)
  %w[Base Point].each { |name| autoload name, File.join(dir, name.downcase) }
end
