# Threads share the sieve's table of primes.
require "prime"
go = false
ths = 6.times.map { |t| Thread.new { nil until go; Prime.first(4000 + t).sum } }
go = true
p ths.map(&:value)
go = false
ths = 6.times.map { |t| Thread.new { nil until go; g = Prime::TrialDivisionGenerator.new; Array.new(200 + t) { g.succ }.last } }
go = true
p ths.map(&:value)
