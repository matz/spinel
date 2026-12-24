class C; def gsub(a, b) = "cg"; end
xs = [C.new, "abc"]
xs.each { |x| p x.gsub(/b/, "Z") }
