# The constants of the library itself: they raised NameError.
require "tempfile"

p Tempfile::VERSION, Tempfile::VERSION.frozen?
