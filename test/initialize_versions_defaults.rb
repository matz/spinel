# Opt's initialize is defined in two files, and the load order leaves which
# one the class ends with to run time (first.rb is required under a
# condition and again from again.rb). Each version has a default of its
# own for `b`: the construction runs the initialize entry of its own
# argument count over both, which fills in the default of the version in
# effect, last.rb's.
require_relative "initialize_versions_defaults/first" if ARGV.empty?
require_relative "initialize_versions_defaults/again"
require_relative "initialize_versions_defaults/last"
p Opt.new(1).v
