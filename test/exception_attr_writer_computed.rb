# A visibility word whose method name only the run knows may close an attribute
# writer: a write on a rescued value of the class raises.
class Listed < StandardError
  attr_accessor :depth
  [:depth=].each { |n| private n }
  def initialize(m = "listed")
    super
    @depth = 4
  end
end
begin
  raise Listed
rescue Listed, IOError => e
  begin
    e.depth = 1
  rescue NoMethodError => n
    p n.class
  end
  p e.depth
end
