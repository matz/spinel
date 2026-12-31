require "bundler/setup"
require "plaingem"

puts Plaingem.twice(ARGV.first.to_i)
