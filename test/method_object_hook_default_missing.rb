class Virtual
  def respond_to_missing?(name, include_private)
    name == :feature && include_private
  end
end

v = Virtual.new
begin
  m = v.method(:feature)
  p m.class, m.name
  m.call(7, answer: 2)
rescue NoMethodError => e
  p e.class, e.name, e.args, e.receiver.equal?(v)
rescue NameError => e
  p e.class
end

begin
  v.public_method(:feature)
rescue NameError => e
  p e.class
end
