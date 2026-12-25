# A MatchData slot that holds nil answers the class tests, respond_to? and
# frozen? as nil does.
"a".match(/z/)
p $~.is_a?(MatchData), $~.kind_of?(MatchData), $~.instance_of?(MatchData)
p $~.respond_to?(:captures), $~.frozen?, MatchData === $~, $~.class
case $~
when MatchData then p :md
when nil then p :nil
end
p Regexp.last_match.is_a?(MatchData), Regexp.last_match.respond_to?(:captures)
p Regexp.last_match.frozen?, MatchData === Regexp.last_match

m = "a".match(/z/)
p m.is_a?(MatchData), m.respond_to?(:captures), m.frozen?, MatchData === m
p(m.is_a?(MatchData) ? m.captures : [])
p m.is_a?(NilClass), m.is_a?(Object), m.respond_to?(:to_a), m.respond_to?(:nil?)

class Holder
  def initialize(text) = @match = text.match(/(z)/)
  def answers = [@match.is_a?(MatchData), @match.respond_to?(:captures), MatchData === @match, @match.frozen?]
end

def answers(match)
  kind =
    case match
    when NilClass then :nil
    when MatchData then :match
    end
  [match.is_a?(MatchData), match.respond_to?(:captures), match.frozen?, kind]
end

def value = "a".match(/z/)

p Holder.new("a").answers, Holder.new("z").answers
p answers("a".match(/z/)), answers("z".match(/(z)/))
p value.is_a?(MatchData), value.respond_to?(:captures), value.frozen?, MatchData === value

# as a whole condition
m = "q".match(/(z)/)
p(m.respond_to?(:captures) ? m.captures : :no)
p :mod if m.respond_to?(:captures)
unless m.respond_to?(:captures) then p :unless end
while m.respond_to?(:captures)
  break p(:loop)
end
def captured(x) = x.respond_to?(:captures) ? x.captures : :no
p captured("q".match(/(z)/)), captured("z".match(/(z)/))
p(Regexp.last_match.respond_to?(:pre_match) ? 1 : 2)

# a module nil has through Object
module Marked; end
class Object
  include Marked
end

case "q".match(/z/)
when Marked then p 1
else p 2
end
p "q".match(/z/).is_a?(Marked), Marked === "q".match(/z/)
