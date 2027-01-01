# An allocate on self in a class method (def self.x, class << self, an
# explicit self receiver) makes an instance of that class, or of the
# subclass the method is called on, with no initialize run: its Integer
# ivars read nil until written. A class no allocate can make keeps its
# Integer ivars as set.
class Resp
  attr_reader :status
  def initialize = @status = 200
  def ok? = @status == 200
end

class Rec
  attr_reader :id, :count
  def initialize
    @id = 1
    @count = 0
  end
  def fill(id) = (@id = id; self)
  def self.blank = allocate
  def self.filled(id) = self.allocate.fill(id)
  class << self
    def raw = allocate
  end
end

class Sub < Rec
  attr_reader :level
  def initialize
    super
    @level = 3
  end
end

r = Resp.new
p r.ok?, r.status + 1
b = Rec.blank
p b.id, b.count, b.id.nil?
p Rec.filled(7).id, Rec.filled(7).count
s = Sub.raw
p s.class, s.id, s.level
p Sub.new.level, Sub.blank.level.nil?
p Rec.new.id + Rec.new.count
