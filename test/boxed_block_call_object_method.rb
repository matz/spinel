# A block call of a name Object defines, on boxed values: Array, Hash and Range keep their own method.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class Object; def map; [yield(9)]; end; end
xs = ["ab", [3, 4], {a: 1}, 5..6, nil, 7, :s]
xs.each { |v| t("m") { v.map { |x| [x] } } }
