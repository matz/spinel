# A class that includes Enumerable and defines freeze (calling super) does
# not skip another class's own freeze on a boxed receiver: each element
# of the Array runs Attr#freeze.
class Members
  include Enumerable

  def initialize
    @list = []
  end

  def freeze
    puts "Members#freeze"
    super
  end
end

class Attr
  def initialize(raw)
    @raw = raw
  end

  def value
    @value = @raw.to_s unless defined?(@value)
    @value
  end

  def freeze
    puts "Attr#freeze"
    value.freeze
    super
  end
end

attr = Attr.new(2)
[attr].each { |a| a.freeze }
p attr.value
p attr.frozen?

mixed = [Attr.new(3), Members.new, "s"]
mixed.each { |m| m.freeze }
p mixed.map(&:frozen?)
p mixed[0].value.frozen?
