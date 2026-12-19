o = Object.new
[
  -> { o.sum(3) },
  -> { Object.new.sum(0.5) },
  -> { o.inject(5) },
  -> { o.inject(:+) },
  -> { o.reduce(1) },
].each do |f|
  begin
    p f.call
  rescue NoMethodError => e
    p [e.message, e.name, e.args]
  rescue TypeError => e
    p [:type_error, e.message]
  end
end
[-> { o.inject(0, :+) }, -> { o.sum }].each do |f|
  begin
    p f.call
  rescue NoMethodError => e
    p [e.message, e.name]
  end
end
p [1, 2].sum(3)
p [1, 2].inject(10, :+)
begin
  [1, 2].inject(5)
rescue TypeError => e
  p e.message
end
