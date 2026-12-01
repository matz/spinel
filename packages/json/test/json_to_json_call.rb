# x.to_json(arg) as CRuby dispatches it: a reopened core class's own
# #to_json answers for its values, a splat passes as many arguments as it
# holds, and x&.to_json(st) on nil evaluates no argument. A reopening
# written `class ::Float` counts, and a nested Integer or JSON where the
# call is does not take the call.
require "json"
class Integer
  def to_json(*a) = "\"int\""
end
class ::Float
  def to_json(*a) = "\"flt\""
end
module App
  class Integer; end
  module JSON; end
  def self.run(st) = [5.to_json(st), 1.5.to_json(st)]
end
class Doc
  def to_json(*args) = args.size.to_s
end
st = JSON::State.new
p 5.to_json(st), 5.to_json, JSON.generate([5])
p "s".to_json(st), [1, { "k" => nil }].to_json(st)
args = []
p Doc.new.to_json(*args), Doc.new.to_json(*[st]), Doc.new.to_json(st)
$n = 0
def make_state = ($n += 1; JSON::State.new)
v = nil
p v&.to_json(make_state), $n
p App.run(st)
