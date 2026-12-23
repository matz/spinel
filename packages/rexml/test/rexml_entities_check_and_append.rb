require "rexml/document"

valid_raw = [
  "plain ascii text",
  "日本語のテキスト",
  "a\tb\nc\rd",
  "日本語 &amp; &lt; &gt; &quot; &apos; &#65; &#x17C; &foo; &あ; 終わり",
  ("日本語 &amp; テスト &lt; &#65; &#x10FFFF; " * 20),
  "&#9;&#10;&#13;&#32;&#x20;&#xD7FF;&#xE000;&#xFFFD;&#x10000;&#x10FFFF;",
  "ascii only binary".dup.force_encoding(Encoding::BINARY),
]

valid_raw.each do |s|
  t = REXML::Text.new(s, true, nil, true)
  p [t.to_s.bytesize, t.value.bytesize]
end

invalid_raw = [
  "a\x00b",
  "a\x01b",
  "a\x08b",
  "a\x0bb",
  "a\x0cb",
  "a\x1fb",
  "a\ufffeb",
  "a\uffffb",
  "a<b",
  "&amp;<",
  "日本語<終わり",
  "&bad<",
  "&amp",
  "日本語 &",
  "&;",
  "&;a;",
  "&a b;",
  "& ;",
  "& ;a;",
  "&# ;a;",
  "&#;",
  "&#x;",
  "&#1x;",
  "&#12a;",
  "&#0;",
  "&#x0;",
  "&#xD800;",
  "&#xFFFE;",
  "&#x110000;",
  "&1abc;",
  "&a<b;",
]

invalid_raw.each do |s|
  begin
    REXML::Text.new(s, true, nil, true)
    p [:ok, s]
  rescue => e
    p [:err, e.class.name, e.message]
  end
end

t1 = REXML::Text.new("", true, nil, false)
100.times { |i| t1 << "chunk#{i}," }
p [t1.value.bytesize, t1.value.start_with?("chunk0,chunk1,"), t1.value.end_with?("chunk99,")]

t2 = REXML::Text.new("a&b", true, nil, false)
p t2.to_s
t2 << "c\r\nd\re" << "<f>"
p [t2.value, t2.to_s]

t3 = REXML::Text.new("head", true, nil, true)
s3 = t3.to_s
t3 << " tail"
p [s3, t3.to_s, s3.equal?(t3.to_s)]
