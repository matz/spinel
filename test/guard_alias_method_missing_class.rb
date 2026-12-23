class Mock
  def initialize(target = nil) = @target = target

  def method_missing(sym, *args, **kwargs, &block)
    return @target.public_send(sym, *args, **kwargs, &block) if @target
    raise NoMethodError, "undefined method '#{sym}'"
  end

  def respond_to_missing?(sym, include_private = false) = !@target.nil? || super
end

class Table < Hash
  alias_method :regular_update, :update unless method_defined?(:regular_update)

  def update(*others)
    others.each { |other| regular_update(other) }
    self
  end
end

t = Table.new
t.update({ b: 2 }, { c: 3 })
p t
m = Mock.new([4, 5])
p m.first, m.respond_to?(:last)
begin
  Mock.new.first
rescue NoMethodError => e
  puts e.message
end
