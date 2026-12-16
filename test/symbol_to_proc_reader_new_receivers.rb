# A Symbol an initialize keeps and a reader answers is a block for `&`
# whichever way the class is named at `new`.
class Opt
  def initialize(v)
    @v = v
  end

  def [](_k) = @v

  def again(v) = self.class.new(v)

  def self.made(v) = new(v)

  def self.up = new(:succ)

  def self.down = self.new(:pred)
end

class Sub < Opt
  def self.odd = new(:odd?)
end

class Sup < Opt
  def initialize(v)
    super(v)
  end
end

Other = Opt

module Keep
  def initialize(v)
    @v = v
  end
end

class Kept
  include Keep

  def [](_k) = @v
end

# no Symbol of these is an Opt's
class Step
  attr_reader :kind

  def initialize(kind)
    @kind = kind
  end

  def self.opt = Opt.class_eval { new(:bit_length) }
end
Pair = Struct.new(:abs, :to_s)

p [1, 2].map(&Opt.new(:succ)[:n])
p [1, 2].map(&Sub.new(:pred)[:n])
p [1, 2].map(&Sup.new(:to_f)[:n])
p [1, 2].map(&Other.new(:even?)[:n])
p [1, 2].map(&Opt.new(:succ).again(:odd?)[:n])
p [1, 2].map(&Kept.new(:-@)[:n])
p [1, 2].map(&Opt.made(:to_s)[:n])
p [1, 2].map(&Opt.up[:n])
p [1, 2].map(&Sub.down[:n])
p [1, 2].map(&Sub.odd[:n])
p [1, 2].map(&Step.opt[:n])
k = ARGV.empty? ? Sub : Opt
p [1, 2].map(&k.new(:abs)[:n])
p Step.new(:floor).kind
p Pair.new(3, 4).abs
