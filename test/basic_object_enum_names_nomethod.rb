# minmax and cycle on a BasicObject: NoMethodError names them, not is_a?
o = BasicObject.new
[:minmax, :cycle].each do |m|
  begin
    o.__send__(m)
  rescue NoMethodError => e
    puts e.message
  end
end
begin; o.minmax; rescue NoMethodError => e; puts e.message; end
begin; o.cycle { }; rescue NoMethodError => e; puts e.message; end
