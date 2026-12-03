# Attribute writers and readers reached by a computed name ("#{k}="), and a
# name no method answers reaching method_missing.
class Rec
  attr_accessor :name, :age
  attr_reader :id
  def initialize(id) = @id = id
  def to_s = "#<Rec #{@id} #{@name} #{@age}>"
end

class Spirit
  def method_missing(m, *args)
    if m.to_s.start_with?("get_")
      "spirit #{m} #{args.inspect}"
    else
      super
    end
  end
  def respond_to_missing?(m, priv = false) = m.to_s.start_with?("get_") || super
  def real = "real"
end

r = Rec.new(7)
{ "name" => "bob", "age" => 42 }.each do |k, v|
  r.send("#{k}=", v)
end
puts r
%w[name age id].each { |k| puts r.send(k).inspect }
begin
  r.send("#{"id"}=", 3)
rescue NoMethodError => e
  puts e.message
end

g = Spirit.new
["real", "get_x", "get_y", "nope"].each do |n|
  begin
    puts g.send(n.dup).inspect
  rescue NoMethodError => e
    puts "NoMethodError: #{e.message}"
  end
end
[r, g].each do |o|
  n = "get" + "_z"
  begin
    puts o.send(n, 1).inspect
  rescue NoMethodError => e
    puts "NoMethodError: #{e.message}"
  end
end
