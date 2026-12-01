# A program's nested App::Errno has its own constants: CRuby's errno names
# are the top-level Errno's alone.
module App; module Errno; X = 1; end; end
p App::Errno.const_defined?(:ENOENT)
p App::Errno.const_get(:X)
p App::Errno.constants.size
p App::Errno.constants
