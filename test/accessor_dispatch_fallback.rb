# A partial set of class methods needs ordinary lookup on the missing
# class. The same dispatch knows how to pass a block to a proc form.
module Config
  class << self
    attr_accessor :adapter
  end
end

class First
  def self.answer = 7
  def self.apply(&block) = block.call(2)
end
class Second
  def self.apply(&block) = block.call(3)
end

def run
  p Config.adapter.apply { |x| x * 2 }
  p Config.adapter.answer
rescue NoMethodError => e
  p e.name
end

Config.adapter = First
run
Config.adapter = Second
run
