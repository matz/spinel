# A beginless String Range cannot step: CRuby raises "#step iteration for
# beginless ranges is meaningless" with a block and "#step for non-numeric
# beginless ranges is meaningless" without one, and "step is required for
# non-numeric ranges" with no stride at all, where the walk answered
# each's "can't iterate from NilClass". An open String Range's include?
# raises its TypeError whatever the argument, where a non-String one was
# answered false.
def t; yield; rescue => e; "#{e.class}: #{e.message}"; end
p t { (..'c').step(1) { |x| p x } }
p t { (..'c').step(1) }
p t { (..'c').step }
p t { (..'c').each { |x| p x } }
p t { ('a'..'e').step(2).to_a }
('a'..'e').step(2) { |x| print x }; puts
p t { (..'c').include?(Object.new) }
p t { (..'c').include?(1) }
p t { (..'c').include?('b') }
p t { ('a'..).member?(Object.new) }
p ('a'..'c').include?(Object.new), ('a'..'c').include?(1), ('a'..'c').include?('b')
r = [(..'c'), ('a'..'c')]
p t { r[0].include?(2) }, t { r[1].include?(2) }, t { r[1].include?('b') }
p t { r[0].step(1) }, t { r[0].step(1) { |x| p x } }
# With a block the message is the iteration's whatever the stride is.
p t { (..'c').step('a') { } }, t { (..'c').step(1.5) { } }, t { (..:c).step('a') { } }
p t { r[0].step('a') { } }, t { (..'c').step('a') }
got = []
p t { ('a'..'aaaa').step('a') { |x| got << x } }, got
p t { ('a'..).step('b') { |x| break x if x.size > 3 } }, t { ('a'..'c').step(nil) { } }, t { ('a'..'c').step(1.5) { } }
# === compares a String with the ends, open or not, and is false for the rest
['aa', 'zz', 1, nil].each { |x| p [('a'..'z') === x, (..'z') === x, ('b'..) === x, ('a'..'z').===(x), (..'z').===(x)] }
p ('a'..'z') === :b, (..'z') === 1
