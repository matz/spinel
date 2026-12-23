def name = "top"

class Label
  def self.label = "#{name}/#{self.name}"
end

puts name
puts Label.label
