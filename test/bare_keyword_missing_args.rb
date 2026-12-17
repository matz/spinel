# The keyword hash follows the positional arguments. An empty ** sends
# no argument and leaves positional values in place.
class MissingKeys
  def probe(xs, h)
    absent(*xs, **h)
  rescue NoMethodError => e
    p e.name, e.args, e.receiver.equal?(self)
  end

  def ordered
    absent((p :positional; 1), value: (p :keyword; "x".upcase))
  rescue NoMethodError => e
    p e.args
  end
end

obj = MissingKeys.new
obj.probe([1, 2], {a: 3})
obj.probe([4], {})
obj.ordered
begin
  absent(k: 3)
rescue NoMethodError => e
  p e.args, e.receiver.equal?(self)
end
