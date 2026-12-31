class Picks
  def initialize(arity, value = :builder)
    @arity = arity
    @value = value
  end

  def method_missing(name, *args, &block) = insert(&block)

  def respond_to_missing?(name, all = false) = true

  def insert(&block)
    @arity ||= block.arity
    if @arity <= 0
      instance_eval(&block)
    else
      yield(self)
    end
  end
end

class Maker
  def initialize = @value = :maker

  def one(s) = s.first { @value }

  def two(s) = s.first { s.second { @value } }

  def answered(s) = s.insert { s.insert { @value } }

  def of_class(s) = s.first { s.second { self.class } }

  def held(s) = s.first { v = @value; [v, s.second { [v, @value] }] }

  def mixed(outer, inner)
    outer.first { [@value, inner.second { @value }, @value] }
  end
end

m = Maker.new

[1, nil].each do |arity|
  p m.one(Picks.new(arity))
  p m.two(Picks.new(arity))
  p m.answered(Picks.new(arity))
  p m.of_class(Picks.new(arity))
  p m.held(Picks.new(arity))
end
[1, nil].each do |outer|
  [1, nil].each do |inner|
    p m.mixed(Picks.new(outer, :outer), Picks.new(inner, :inner))
  end
end
