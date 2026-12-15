require "delegate"

class PartsList < DelegateClass(Array)
  def initialize = super([])
  def first = "first: #{super}"
end

list = PartsList.new
list << "att1"
list.push("body")
p list.size
p list.first
p list.map(&:upcase)
