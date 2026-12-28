# A plugin loader's glob of no head or tail ("*.rb") names every file of the
# program but the entry, which Gem.find_files does not answer: the loader's
# require does not name the entry, and the program compiles. Nor does it
# answer a file of the compiler's builtins/ (its own Gem's): a glob that
# names one finds nothing, and the loader requires nothing.
$LOAD_PATH.unshift File.join(__dir__, "gem_find_files_star")
module Plugins
  def self.load_all
    Gem.find_files("*.rb").each { |path| require path }
  end
end
require "star_lib"
p STAR_LIB
Plugins.load_all if ARGV.include?("--load-all")
Gem.find_files("builtins/gem*.rb").each { |path| require path }
p Gem.find_files("builtins/gem*.rb")
