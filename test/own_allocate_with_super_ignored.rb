class K7
  def self.allocate
    o = super
    o.instance_variable_set(:@x, 1)
    puts "custom allocate"
    o
  end
  def x = @x
end
class K8 < K7; end
p K7.allocate.x
p K8.allocate.x
p K7.new.x
