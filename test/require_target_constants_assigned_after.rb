# A required path made of a constant that a file required later assigns again names the file of the value it has there
require_relative "fixtures/require_target_constants_changed/#{RUBY_ENGINE}"
require_relative "fixtures/require_target_constants_changed/assigns"
puts RUBY_ENGINE
