module M
  def self.extend_object(obj)
    puts "extend_object"
    super
  end

  def self.extended(obj)
    puts "extended"
  end
end

[5, "s", nil, true, false, :sym, Object, 2.5].each do |bad|
  begin
    Object.new.extend(bad, M)
  rescue TypeError => e
    puts "#{e.class}: #{e.message}"
  end
end

o = Object.new
begin
  o.extend(M, 5)
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end
p o.singleton_class.include?(M)

o.extend(M)
p o.singleton_class.include?(M)
