# x.to_json(state) puts the State's depth back where it was when the walk
# raises (a NestingError on a cycle), as json's generator does.
require "json"
ary = []; ary << ary
s = JSON::State.new(depth: 1)
begin; ary.to_json(s); rescue JSON::NestingError => e; p e.message; end
p s.depth
s2 = JSON::State.new(depth: 1)
begin; s2.generate(ary); rescue JSON::NestingError => e; p e.message; end
p s2.depth
hash = {}; hash[:a] = hash
s3 = JSON::State.new(depth: 1)
begin; hash.to_json(s3); rescue JSON::NestingError => e; p e.message; end
p s3.depth
s4 = JSON::State.new(depth: 2, indent: "  ")
puts [1, [2]].to_json(s4)
p s4.depth
