# A boxed OpenStruct takes one key: any other count is an ArgumentError.
require "ostruct"
def t; yield; rescue StandardError => e; puts "#{e.class}: #{e.message}"; end
L = [OpenStruct.new(a: 1), nil]
i = 0
L.each { |x| t { p x[] } }
L.each { |x| t { p x[0, 1] } }
L.each { |x| t { x[0, 1] = "z"; puts "stored" } }
L.each { |x| t { x[i, "a".size] = "z"; puts "stored" } }
