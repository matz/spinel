# instance_method by a name only the run gives takes an attribute's writer,
# a Struct member's included, as it takes the reader. The writer's name was
# looked up as a method's (NameError: undefined method 'a=').
class App
  attr_accessor :a
  attr_reader :r
  attr_writer :w
  def start = 1
end
class Sub < App
end
app = Sub.new
[App, Sub].each { |k| p k.name }
[:a, :a=, :r, :w=, :start].each { |m| p App.instance_method(m).arity, Sub.instance_method(m).name }
[:a=, :a].each { |m| p App.instance_method(m).bind(app).call(*(m == :a= ? [4] : [])) }
App.instance_methods(false).sort.each { |m| p [m, App.instance_method(m).arity] }

S = Struct.new(:x, :y)
s = S.new(1, 2)
S.instance_method([:x=, :y=][ARGV.size]).bind(s).call(7)
p s
[:x, :x=].each { |m| p S.instance_method(m).arity }

%i[r= w zz].each do |m|
  App.instance_method(m)
rescue NameError => e
  puts e.message
end
