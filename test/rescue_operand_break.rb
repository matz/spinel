v = [1].each do
  begin
    raise "oops"
  rescue (begin
            break $!
            StandardError
          end)
    -1
  ensure
    puts "ens"
  end
end
p v
p $!
