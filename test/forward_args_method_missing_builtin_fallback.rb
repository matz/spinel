class Handler
  def method_missing(name, ...)
    name == :handled ? target(...) : super
  end

  def target(**kw) = kw
end

class OtherHandler
  def method_missing(name, *args) = args
end

begin
  Handler.new.unknown(1)
rescue NoMethodError => e
  p e.name, e.args
end
p Handler.new.handled(x: 4)
begin
  Handler.new.unknown(1, 2, k: 3) { :unused }
rescue NoMethodError => e
  p e.name, e.args
end
begin
  Handler.new.handled(1)
rescue ArgumentError
  p :bad_count
end
