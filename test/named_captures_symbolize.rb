# named_captures(symbolize_names: false) asks for the string keys the
# no-argument form gives. The argument was ignored -- any argument meant
# symbolize -- and the keys came back as symbols.
m = "2024-01".match(/(?<y>\d+)-(?<mo>\d+)/)
p m.named_captures(symbolize_names: false)
p m.named_captures(symbolize_names: true)
p m.named_captures
p m.named_captures(symbolize_names: nil)
# a ** splat after the literal may bind the key again, and CRuby's later
# value wins: the Symbol keys stay. A splat before it is overridden by
# the literal, so the String keys hold.
opts = { symbolize_names: true }
p m.named_captures(symbolize_names: nil, **opts)
p m.named_captures(symbolize_names: false, **opts)
p m.named_captures(**opts, symbolize_names: false)
p m.named_captures(**opts, symbolize_names: nil)
