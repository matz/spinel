# Hash#include? / key? / [] / fetch with a key of a builtin kind the table's keys can never be
hs = { "k" => 1 }
hi = { 1 => 1 }
hy = { k: 1 }
p hs.include?(StandardError.new("e")), hi.include?(StandardError.new("e")), hy.key?(StandardError.new("e"))
p hs.include?(1..2), hi.include?(1..2), hy.include?(1..2)
p hs.include?(proc { 1 }), hi.include?(proc { 1 }), hy.include?(proc { 1 })
p hs.include?(Time.at(0)), hi.include?(Time.at(0)), hy.include?(Time.at(0))
p hs.include?("k".match(/k/)), hi.include?(Random.new(1)), hy.include?(Mutex.new)
p hs.include?(1r), hi.include?(1i), hy.include?(Thread.current)
p hs[StandardError.new("e")], hi[1..2], hy[proc { 1 }]
p hs.fetch(:x, 5), hi.fetch(Time.at(0), 6)
def rt_match(re, s) = re.is_a?(String) ? s.include?(re) : 0
p rt_match(StandardError.new("e"), { "k" => 1 }) if ARGV.size > 99
p rt_match("k", { "k" => 1 })
