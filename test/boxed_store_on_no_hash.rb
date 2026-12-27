# `store` is Hash's alone: on a boxed value of another class it is a
# NoMethodError naming store, where a Struct, an OpenStruct and a Thread took it
# as []= and kept the value.
require "ostruct"
S = Struct.new(:q)
class Sub < Hash; end

def try
  yield
rescue StandardError => e
  puts "#{e.class} #{e.message[/undefined method '\w+'/]} #{e.args if e.is_a?(NoMethodError)}"
end

ALL = [S.new(1), OpenStruct.new(q: 1), Thread.current, [1, 2], +"abc", 5, nil, :a, {q: 1}, Sub.new]
ALL.each { |x| try { x.store(:q, 9); puts "stored" } }
ALL.each { |x| try { p x.store("q", "v") } }
ALL.each { |x| try { x.store(0, 1); puts "stored" } }
p ALL[0].q, ALL[1].q, ALL[3], ALL[4], ALL[8], ALL[9]
ALL.first(2).each { |x| x[:q] = 7; p x[:q] }
