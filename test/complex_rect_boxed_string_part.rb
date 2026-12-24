b = ["3", nil][0]
[->{ Complex.rect(1, b) }, ->{ Complex.rect(b, 2) }, ->{ Complex.polar(1, b) }].each do |f|
  begin; p f.call; rescue TypeError => e; puts "TypeError #{e.message}"; end
end
