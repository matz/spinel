# A bare call inside a yielding method that only subclasses answer: the
# method's proc-form clone (made for a forwarded `&block`) dispatches on
# self, and each subclass that defines the callee keeps its arm there.
module Single
  module ClassMethods
    def instance
      @instance ||= new
    end
  end
  def self.included(klass)
    klass.extend(ClassMethods)
  end
end

class Top
  include Enumerable
  include Single
  class << self
    include Enumerable
  end
  def self.each(generator = Gen2.new)
    return instance.each(generator) unless block_given?
    instance.each(generator) { |p| yield p }
  end
  def each(generator = Gen2.new, &block)
    generator.each(&block)
  end
end

class Gen
  include Enumerable
  def each
    return self.dup unless block_given?
    while true
      yield succ
    end
  end
end

class Gen2 < Gen
  def initialize
    @last = 0
  end
  def succ
    @last += 1
  end
end

class Gen3 < Gen
  def initialize
    @last = 1
  end
  def succ
    @last *= 2
  end
end

p Top.first(3)
p Top.instance.each(Gen3.new).first(4)
seen = []
Top.instance.each(Gen3.new) { |v| seen << v; break if seen.size == 3 }
p seen
