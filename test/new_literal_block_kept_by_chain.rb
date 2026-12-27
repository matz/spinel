# K.new keeps its block where an initialize or a new on K's chain uses one.
class A; def initialize = @x = 1; def x = @x; end
class B < A; end
class C; def initialize = @x = yield; def x = @x; end
class D < C; end
class E < A; def self.new(*) = yield; end
class F < E; end
p B.new { 9 }.x, D.new { 7 }.x, E.new { 5 }, F.new { 6 }, A.new { 1 }.x
p Queue.new { 3 }.size, String.new("a") { 3 }, Object.new { 2 }.class
K = Class.new(C)
p K.new { 8 }.x
require "timeout"
p Timeout.timeout(2) { 4 }
