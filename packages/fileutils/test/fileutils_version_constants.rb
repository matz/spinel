# The constants of the library itself: they raised NameError.
require "fileutils"

p FileUtils::VERSION, FileUtils::VERSION.frozen?
