%w[< > ! _].each do |m|
  begin
    p [1].pack(m)
  rescue ArgumentError => e
    puts "ArgumentError #{m}"
  end
end
