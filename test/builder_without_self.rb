class Picks
  def initialize(arity)
    @arity = arity
    @value = :builder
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

  def no_self(s) = s.first { 5 }

  def two_no_self(s) = s.first { s.second { [7] } }
end

m = Maker.new
[1, nil].each do |arity|
  p m.one(Picks.new(arity))
  p m.no_self(Picks.new(arity))
  p m.two_no_self(Picks.new(arity))
end
