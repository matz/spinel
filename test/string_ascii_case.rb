[(+"aB\0z").force_encoding("US-ASCII"), (+"éAz").force_encoding("US-ASCII"), "éAz".b, "éAz"].each do |text|
  [text.upcase, text.downcase, text.swapcase, text.capitalize, text.downcase(:fold)].each do |result|
    p [result.bytes, result.encoding.name]
  end
end
