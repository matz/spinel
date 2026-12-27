# A class with its own each_key beside a Struct, an Enumerable and a Hash subclass that have none or their own.
def t(l); yield; rescue StandardError => e; puts "#{l} #{e.class}: #{e.message}"; end
A = Struct.new(:a) do
  def each_key; yield :mine; end
end
B = Struct.new(:b)
class C; def each; yield 1; end; include Enumerable; end
class H < Hash; end
h = H.new; h[:z] = 1
L = [A.new(1), B.new(2), C.new, h, {q: 1}]
L.each { |x| t(1) { x.each_key { |k| p k } } }
L.each { |x| t(2) { x.each_value { |k| p k } } }
L.each { |x| t(3) { x.each_pair { |k| p k } } }
[B.new(2), {q: 1}].each { |x| t(4) { x.each_key { |k| p k } } }
