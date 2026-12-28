# Plugins the glob names and the program does not require: a compiled program
# does not find them, and the compiler names them in a warning. A glob it
# cannot read (computed, or of two `*`) raises NotImplementedError where it runs.
$LOAD_PATH.unshift File.join(__dir__, "gem_find_files_left_out")
require "gfl/have_plugin"
p Gem.find_files("gfl/*_plugin.rb").map { |f| File.basename(f) }
[-> { Gem.find_files("g*/*_plugin.rb") }, -> { Gem.find_files(["gfl/", "*.rb"].join) }].each do |ask|
  ask.call.each { |f| puts f }
rescue NotImplementedError => e
  puts e.message
end
