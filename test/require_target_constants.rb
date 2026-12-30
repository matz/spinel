# A required path made of a constant that the target fixes is known at compile time, as numo-narray's
# `require "numo/narray.#{RUBY_PLATFORM.include?('darwin') ? 'bundle' : 'so'}"`
require_relative "fixtures/require_target_constants/#{RUBY_PLATFORM.include?("no such platform") ? "other" : "named"}"
require_relative "fixtures/require_target_constants/" + (RUBY_PLATFORM == "none" ? "two" : "one")
begin
  require "require_target_constants/#{RUBY_PLATFORM.include?("no such platform") ? "named" : "missing"}"
rescue LoadError => e
  puts e.message
end

p RequiredByTarget.new.answer, ONE_OF_TWO
