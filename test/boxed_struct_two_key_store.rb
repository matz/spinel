# A two-key store as the only index call of a program: a boxed Struct still
# answers with the count its []= takes.
S = Struct.new(:q)
def t; yield; rescue StandardError => e; puts "#{e.class}: #{e.message}"; end
L = [S.new(1), 5, nil]
L.each { |x| t { x[0, 1] = "z"; puts "stored" } }
