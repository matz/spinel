# A `return` in a define_method block of a required file leaves the method
# the block defines.
require_relative "required_file_define_method_return_lib/example"
puts Example.new.value
p Example.new.pick(-1), Example.new.pick(1)
p Example.k
