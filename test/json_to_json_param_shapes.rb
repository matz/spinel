# spinel: gc-stress
# JSON.generate calls a #to_json of each of these parameter lists with the
# State: `(...)`, `(*)`, `(state)`, `(s = nil, *r)` and `(*a, **k)`, beside
# each other and through a forwarder to a core value's #to_json. One of
# optional keywords alone raises ArgumentError, as the State is one argument.
require "json"
class A; def to_json(...) = [1, "a"].to_json(...); end
class B; def to_json(*) = [2, "b"].to_json(*); end
class C; def to_json(state) = (p state.is_a?(JSON::State); "3"); end
class E; def to_json(s = nil, *r) = (p [s.is_a?(JSON::State), r]; "4"); end
class F; def to_json(*a, **k) = (p [a.size, a[0].is_a?(JSON::State), k]; "5"); end
puts JSON.generate([A.new, B.new])
puts JSON.generate([C.new])
puts JSON.generate([E.new])
puts JSON.generate([F.new])
puts JSON.generate([A.new, E.new, F.new], {})
puts JSON.pretty_generate([A.new, F.new])
puts JSON.dump([E.new])
p F.new.to_json(1, k: 2), E.new.to_json(7, 8)
begin
  [1].to_json(1, 2)
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end
args = []
p [3].to_json(*args), {"a" => 1}.to_json(*[JSON::State.new])

class R
  def to_json(resolver: nil) = "\"r\""
end
[-> { JSON.generate([R.new]) }, -> { JSON.generate([R.new], {}) }, -> { JSON.pretty_generate([R.new]) },
 -> { JSON.dump([R.new]) }, -> { [R.new].to_json }].each do |f|
  begin
    puts f.call
  rescue ArgumentError => e
    puts "ArgumentError: #{e.message}"
  end
end
p R.new.to_json

# a positional parameter and a splat handed on to a core value's #to_json
class O; def to_json(s = nil, *r) = [1].to_json(s, *r); end
class P; def to_json(*a) = {"k" => 2}.to_json(nil, *a); end
puts JSON.generate([O.new]), JSON.generate([O.new], {}), O.new.to_json
begin
  O.new.to_json(1, 2)
rescue ArgumentError => e
  puts "AE: #{e.message}"
end
begin
  puts JSON.generate([P.new])
rescue ArgumentError => e
  puts "AE: #{e.message}"
end
