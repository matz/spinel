%w[index rindex byteindex byterindex].each do |m|
  [[], ["b", 1, 0]].each do |args|
    begin
      p "abc".send(m, *args)
    rescue => e
      puts "#{m}(#{args.size}): #{e.class}: #{e.message}"
    end
  end
  p "abc".send(m, "b"), "abc".send(m, "b", 1)
end
