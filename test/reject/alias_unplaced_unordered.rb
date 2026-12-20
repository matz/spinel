# Two unplaced files with no unconditional require edge between them:
# send(x) may invoke go() to load stamp.rb before override.rb, so stamp.rb's
# alias genuinely depends on runtime load order and must be refused.
class Base
  def full(s) = "main:#{s}"
end
def go(path) = require(path)
x = gets.to_s.chomp
send(x) unless x.empty?
require_relative "alias_unplaced_unordered_lib/override"
require_relative "alias_unplaced_unordered_lib/stamp"
p Base.new.short("x")
