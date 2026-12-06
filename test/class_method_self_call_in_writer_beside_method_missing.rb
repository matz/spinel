# A writer call on a receiver that may be a class with method_missing is
# split, and the split holds the written value in a new node. A `self.`
# call that is the written value is under the new node.

class W
  def method_missing(name, *args) = puts("mm:#{name}:#{args.inspect}")
end

class Plain
  attr_accessor :a, :b, :c

  def tag = 5

  def fill(o)
    o.a = self.tag
    o.b = self.tag + 1
    o.c = [1, 2].map { |x| x + self.tag }.sum
  end
end

class Time
  class << self
    attr_accessor :zd

    def fill(o)
      o.a = self.zd
      o.b = self.zd.to_s
      o.c = [1, 2].map { |x| [x, self.zd] }
    end
  end
end

pl = Plain.new
p pl.fill(W.new)
p pl.fill(pl)
p pl.a, pl.b, pl.c

Time.zd = :utc
p Time.fill(W.new)
p Time.fill(pl)
p pl.a, pl.b, pl.c
