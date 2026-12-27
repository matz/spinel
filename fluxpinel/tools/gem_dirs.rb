# gem_dirs.rb -- the lib directories of the libraries of --irb, as a C
# header (build/gem_dirs.h).
#
# Usage: ruby tools/gem_dirs.rb LIBS NAME...
#
# IRB, Reline, rdoc, did_you_mean and the Ruby library of prism are pure
# Ruby. `make libs` puts them in LIBS (deps/libs), at the versions of
# IRB_LIBS (tools/fetch_libs.rb). FX_GEM_DIRS holds LIBS/NAME/lib of each
# NAME, joined by ":", and every program has them at the end of $LOAD_PATH
# (src/main.c), so that `require "reline"` works with no RUBYLIB. No
# directory is one of CRuby.
#
# A library that LIBS does not have prints a warning and stays out: --irb
# then does not start. With no library found, the header defines nothing.
# The directories of GEM_DIRS_FIRST ("a:b") come before those of the
# libraries. With GEM_DIRS_AS, the header names that directory in the
# place of LIBS: the one where an install puts the libraries.

libs, *names = ARGV
abort "usage: ruby tools/gem_dirs.rb LIBS NAME..." if names.empty?

first = ENV.fetch("GEM_DIRS_FIRST", "").split(File::PATH_SEPARATOR).reject(&:empty?)
as = ENV.fetch("GEM_DIRS_AS", "")
found, missing = names.partition { |name| Dir.exist?(File.join(libs, name, "lib")) }
unless missing.empty?
  warn "gem_dirs.rb: --irb of this build will not start: no #{missing.join(', ')} in #{libs}. Run `make libs`."
end
dirs = found.map { |name| File.join(as.empty? ? libs : as, name, "lib") }

puts "/* the lib directories of the libraries of --irb (tools/gem_dirs.rb) */"
puts "#define FX_GEM_DIRS #{(first + dirs).join(File::PATH_SEPARATOR).inspect}" unless dirs.empty?
