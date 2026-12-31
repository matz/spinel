# A required path made of a constant that a file required ahead assigns again names the file of the new value
require_relative "fixtures/require_target_constants_changed/assigns"
require_relative "fixtures/require_target_constants_changed/other"
p require_relative("fixtures/require_target_constants_changed/#{RUBY_ENGINE}")
