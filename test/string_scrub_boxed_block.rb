# Keep the receiver boxed even when integers have a native representation.
["a\xffb\xfec", "ok", "\xff".b, :other].each do |s|
  begin
    p s.scrub { |bad| "<#{bad.bytes.first}>" }.bytes
    p s.scrub(nil) { "?" }.bytes
    p s.scrub("!") { "?" }
  rescue ArgumentError, NoMethodError => e
    p e.class.name
  end
end
