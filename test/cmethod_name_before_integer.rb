def name = 7

class Tag
  def self.label = "#{name}/#{self.name}"
end

puts name + 1
puts Tag.label
