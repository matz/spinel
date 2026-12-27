# An operator's Symbol as the block of a reopened Enumerable's inject takes
# the values the method yields: a receiver and one argument.
module Enumerable
  def inject(*a) = yield(*a)
  def reduce(a) = yield(*a)
end

def try
  p yield
rescue ArgumentError => e
  puts e.message
end

try { [0].inject(1, 2, 3, &:+) }
try { (0..1).inject(1, 2, 3, &:-) }
try { {a: 0}.inject(1, &:+) }
try { [0].inject([1, 2], &:+) }
try { [0].reduce([5, 3], &:-) }
try { ["x"].reduce(["a", 3], &:*) }
try { {a: 0}.reduce([[1], [2]], &:+) }
try { [0].reduce([1, 2, 3], &:+) }
try { [0].reduce([], &:+) }
