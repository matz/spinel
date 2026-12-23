class Other
  def self.at(*args) = [:class, args]
  def at(*args) = [:instance, args]
  def [](i) = [:index, i]
end

def trace(x)
  p x
  x
end

values = [[1, 2], Other, Other.new, "abc", nil]
values.each do |v|
  begin
    p v.at(trace(0..1))
  rescue NoMethodError => e
    p e.name
  rescue TypeError => e
    p e.class
  end
end

[{}, {k: 1}].each do |kw|
  values.each do |v|
    begin
      p v.at(**trace(kw))
    rescue NoMethodError => e
      p e.name
    rescue TypeError, ArgumentError => e
      p e.class
    end
  end
end
