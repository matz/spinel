require_relative "convenc"

def show(text, result)
  p result.bytes, result.encoding.name, result.equal?(text)
end

["abc", "abc".b, "é", "\xff".b, "a\0b"].each do |text|
  [0, 1].each do |target|
    show(text, ConvEnc.convert(text, nil, target))
    show(text, ConvEnc.export(text, target))
  end
  show(text, ConvEnc.convert(text, 0, nil))
  show(text, ConvEnc.convert(text, 1, 1))
end

binary = "a\x00b".b
show(binary, ConvEnc.convert(binary, 0, 1))
utf8 = "é"
show(utf8, ConvEnc.convert(utf8, 1, 0))
