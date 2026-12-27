# A second number in a Complex string is an imaginary part only behind a sign
["1.2.3i", "1/2/3i", "1e2.5i", "1.5e1.5i", "1.2+0.5i", "1.2-0.5i", "1/2+0.5i", "1+i", "1-i"].each do |s|
  begin
    c = Complex(s)
    p [c.real.to_f, c.imaginary.to_f]
  rescue ArgumentError => e
    puts e.class
  end
  p Complex(s, exception: false).nil?
  c = s.to_c
  p [c.real.to_f, c.imaginary.to_f]
end
begin
  Complex("1/2.5/2i")
rescue ArgumentError => e
  puts e.class
end
