# A class method def, then a `class << self` accessor of the same name:
# a call made before the accessor is declared runs the def, as in CRuby;
# from the declaration on, the accessor answers

module Settings
  def self.level = :default
  p level
  class << self
    attr_reader :level
  end
  p level
  @level = :set
  p level
end
p Settings.level

class Counter
  def self.count = 0
  def self.report = "count=#{count.inspect}"
  p count
  puts report
  class << self
    attr_accessor :count
  end
  p count
  self.count = 5
  p count
  puts report
end
p Counter.count

class Sub < Counter; end
p Sub.count
