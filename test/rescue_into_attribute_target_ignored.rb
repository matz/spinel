class Box; attr_accessor :v; end
o = Box.new
o.v = "init"
begin
  raise "x"
rescue => o.v
end
puts o.v.class
h = {}
begin
  raise "y"
rescue => h[:e]
end
p h[:e].class
