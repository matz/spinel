# each_key as the only such walk of a program: a boxed Struct has none, a Hash has.
def t(l); yield; rescue StandardError => e; puts "#{l} #{e.class}: #{e.message}"; end
B = Struct.new(:b)
[B.new(2), {q: 1}].each { |x| t(4) { x.each_key { |k| p k } } }
