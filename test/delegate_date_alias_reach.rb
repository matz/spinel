require "delegate"
require "date"
p SimpleDelegator.new(Time.at(0).utc).iso8601(3) if ARGV.length > 0
p SimpleDelegator.new(Time.at(0).utc).year
