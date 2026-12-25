class W
  def self.new(*a, &b)
    puts "own new #{a.inspect}"
    super
  end
  def initialize(*); end
end
W.new(7)
puts "done"
