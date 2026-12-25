h = {"a"=>1, "b"=>2, "c"=>3, "d"=>4}
begin
  h.each { |k, v| h.delete(k); h["z"] = 1 if k == "a" }
  puts "no error"
rescue RuntimeError => e
  puts e.message
end
