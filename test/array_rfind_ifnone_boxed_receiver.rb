# Array#rfind(ifnone) { } on a value read out of a mixed Array: the last
# match, or what the ifnone callable answers when nothing matches.
x = [nil, -> { 9 }, 7]
p [[1, 2, 3], nil][0].rfind(x[1]) { |v| v > 3 }
a = [[1, 2, 3], nil][0]
p a.rfind(-> { :none }) { |v| v > 1 }
p a.rfind(nil) { |v| v > 5 }
p a.rfind { |v| v.odd? }
calls = 0
p a.rfind(-> { calls += 1; :miss }) { |v| v > 9 }
p calls
p [1, 2, 3].rfind(-> { 0 }) { |v| v > 3 }
