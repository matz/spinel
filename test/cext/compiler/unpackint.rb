require_relative "unpackint"
["", "\0", "\x80", "\xff", "\x01\x23\x45\xef", "\xff" * 8, "\0" * 8, "\x80" + "\0" * 11].each do |bytes|
  [1, 2, 4].each do |width|
    next unless bytes.bytesize % width == 0
    %w[Mm Ml Lm Ll Ln].each do |order|
      ["", "2", "-", "2-", "g"].each do |sign|
        p UnpackInt.unpack(bytes, width, 0, order + sign)
      end
    end
  end
end
p UnpackInt.unpack("\x01", 1, 0, "mb")
[1, 4, 8, 13].each do |skip|
  %w[Mm Ll Ml2 Lm2-].each do |order|
    p UnpackInt.unpack("\x12\xab\xfe\xff", 2, skip, order)
  end
end
["", "M", "m", "MLm", "Llm"].each do |order|
  begin
    p UnpackInt.unpack("ab", 1, 0, order)
  rescue ArgumentError => e
    p e.message
  end
end
%w[Mm Ml2 Ll- Lm2-].each do |order|
  p UnpackInt.unpack("\x01\xfe\x80\x55" * 16, 4, 3, order)
end
[0, 1].each do |width|
  begin
    p UnpackInt.unpack("ab", width, 8, "Mm")
  rescue ArgumentError => e
    p e.message
  end
end
