class Array
  def self.new(*) = [:mine]
end
p Array.new.size, Array.new.empty?
