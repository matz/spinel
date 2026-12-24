p((1.0..3.0).to_a.size) rescue puts "to_a: #{$!.class}"
r = 1.0..3.0
begin; p [*r]; rescue => e; puts e.class; end
