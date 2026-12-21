class Mine
  def at(*args) = :mine
end
[/a/.match("a"), (Time.at(0)..Time.at(1)), Mine.new, [1,2]].each do |v|
  begin
    p v.at
  rescue NoMethodError => e
    p e.name
  rescue ArgumentError
    p :wrong
  end
  begin
    p v.at(0)
  rescue NoMethodError => e
    p e.name
  end
end

[[3, 4], Mine.new].each do |v|
  begin
    p v.at(Mine)
  rescue TypeError => e
    p e.class
  end
end
