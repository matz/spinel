["", "a", "a\0b", "a\0c", "日本語", "\xFF\0b".b, "x" * 1024].each do |key|
  copy = +""
  copy << key
  p [copy.hash == key.hash, { key => 1 }[copy]]
  copy << "\0z"
  p [copy.hash == (key + "\0z").hash, { key => 1 }[copy]]
end
