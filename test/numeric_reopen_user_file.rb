# A user file whose path ends in builtins/numeric.rb still defines a
# program method. Both numeric tags must reach the reopening.
require_relative 'fixtures/notbuiltins/numeric'
[1, 2.5].each { |x| p x.probe }
