Encoding.list.each do |enc|
  p enc if enc.dummy?
end
p Encoding.find("UTF-16LE"), Encoding::BINARY
p [Encoding.find("IBM037"), Encoding::UTF_8]
