# a class method that calls an overridden one bare and also uses `self` as a
# value: each class answers with itself and its own override
class Base
  K = 1
  def self.tag = "base"
  def self.helper(k, t) = "#{k.name}/#{t}"
  def self.describe(x) = "#{self}:#{tag}:#{x}"
  def self.pair = [self, tag]
  def self.via = helper(self, tag)
  def self.nested = helper(self, helper(self, tag))
  def self.explicit = self.tag + "!" + tag
  def self.named = "#{self.name}-#{tag}"
  def self.cmp(k) = [self == k, equal?(k), k.equal?(self), self <= k, tag]
  def self.konst = [self::K, tag]
  def self.keyed = { self => tag }
  def self.each_one = [1, 2].map { |i| "#{self}#{i}#{tag}" }
  def self.lam = -> { [self, tag] }
  def self.reg(list)
    list << self
    list << tag
    list
  end
  def self.me
    print tag, " "
    self
  end
  def self.kind(o)
    case o
    when self then "is #{tag}"
    else "not #{tag}"
    end
  end
  def self.swap
    k = self
    k = k.superclass if tag == "one"
    [k, tag]
  end
end
class One < Base
  K = 2
  def self.tag = "one"
end
class Two < Base
  def self.tag = "two"
  def self.helper(k, t) = "<#{k}|#{t}>"
end
class Sub < Two
  K = 3
end
class Low < Sub
  def self.tag = "low"
end

p Base.describe(1), One.describe(1), Two.describe(2), Sub.describe(3), Low.describe(4)
p Base.via, One.via, Two.via, Sub.via, Low.via
p Base.konst, One.konst, Two.konst, Sub.konst, Low.konst
p One.me, Sub.me, Low.me
p One.cmp(Base), Sub.cmp(Two), Low.cmp(Low), Base.cmp(One)
[Base, One, Two, Sub, Low].each do |k|
  p k.describe(0), k.pair, k.via, k.nested, k.explicit, k.named, k.cmp(Two), k.konst, k.keyed.to_a
  p k.each_one, k.lam.call, k.reg([0]), k.me, k.kind(Sub.new), k.kind(One.new), k.swap
end
