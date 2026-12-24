# The constants of the library itself: they raised NameError.
require "pathname"

p Pathname::VERSION, Pathname::VERSION.frozen?, Pathname::SEPARATOR_PAT
