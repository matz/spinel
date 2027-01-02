# A top-level def named as a builtin's iterator, in a required file: the block of `[1].each` stays the builtin's, and
# its return leaves the lambda.
require_relative "top_def_iterator_name_required_lib/each"
p 3.each { |x| x + 1 }
p [3].each { |x| x + 1 }
