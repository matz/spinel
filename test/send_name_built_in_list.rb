# A send whose name is an element of a list the program builds (`map` with an
# interpolated name, transform_keys, zip, a Hash filled in a loop), handed to
# the block of an iterator: it reaches the methods of those names. The name
# counted as one of the program's literals (NoMethodError).
class Box
  attr_accessor :size
  def show_size = puts("size #{size}")
end
app = Box.new

%w[size].map { |k| "#{k}=" }.each { |m| app.send(m, 3) }
p app.size
{ "size" => 4 }.transform_keys { |k| :"#{k}=" }.each { |k, v| app.send(k, v) }
p app.size
%w[size].map { |k| "#{k}=" }.zip([5]).each { |m, v| app.send(m, v) }
p app.size
"size=6".split(",").to_h { |kv| kv.split("=") }.each { |k, v| app.send("#{k}=", v) }
p app.size
names = []
%w[size].each { |k| names << "show_#{k}" }
names.each { |m| app.send(m) }
h = {}
%w[size].each { |k| h["#{k}="] = 7 }
h.each { |m, v| app.send(m, v) }
h.each_pair { |(m, v)| p m, v }
h.keys.each { |m| app.send(m, 8) }
p app.size
%w[size].each_with_index.map { |k, i| ["#{k}=", i] }.each { |(m, v)| app.send(m, v) }
p app.size
